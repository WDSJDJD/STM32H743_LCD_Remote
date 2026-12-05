<#
.SYNOPSIS
    CubeMX 重新生成代码之后，一键恢复 Keil (MDK-ARM) 工程里的手工改动。

.DESCRIPTION
    每次在 STM32CubeMX 里点 “GENERATE CODE”，MDK-ARM\*.uvprojx 都会被整个重写，
    下面这些手工加的东西会全部丢失：

      1. LVGL 源文件组（约 220 个 .c）
      2. USER 源文件组（lcd / touch / lv_port_disp / lv_port_indev / ui / 生成的字体）
      3. include 路径： ..\LVGL\lvgl 、 ..\LVGL 、 ..\USER
      4. 预定义宏： LV_CONF_INCLUDE_SIMPLE
      5. IRAM2 (AXI SRAM 0x24000000) 大小缩到 0x60000，
         把顶部 128KB 留给 LVGL 的堆（LV_MEM_ADR = 0x24060000）
      6. startup_stm32h743xx.s 里的 Stack_Size / Heap_Size（0x2000 / 0x1000）
      7. 编译器要选 AC6（LVGL v9 用 AC5 编不过）

    本脚本把上面这些重新打上。**可以反复运行**（幂等），已存在的内容不会重复添加。

.PARAMETER Uvprojx
    Keil 工程文件路径。默认自动在 <工程根>\MDK-ARM\ 下找唯一的 .uvprojx。

.PARAMETER DryRun
    只报告将要做什么，不写文件。

.EXAMPLE
    .\patch_keil_project.ps1
    .\patch_keil_project.ps1 -DryRun

.NOTE
    本文件带 UTF-8 BOM。如果没有 BOM，Windows PowerShell 5.1 会按 ANSI(GBK) 读，
    中文注释会把语法搞崩 —— 用记事本另存为时务必保持 UTF-8 带 BOM。
#>

[CmdletBinding()]
param(
    [string]$Uvprojx,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'

# ============================================================ 常量
# LVGL 里要排除的目录（平台/GPU 专用，或者第三方解码器，本项目用不到）
$LVGL_EXCLUDE = @(
    'libs\', 'draw\nxp\', 'draw\renesas\', 'draw\opengles\', 'draw\sdl\',
    'draw\vg_lite\', 'draw\nema_gfx\', 'drivers\nuttx\', 'drivers\qnx\',
    'drivers\sdl\', 'drivers\uefi\', 'drivers\wayland\', 'drivers\windows\',
    'drivers\x11\', 'drivers\glfw\', 'drivers\evdev\', 'drivers\libinput\',
    'stdlib\uefi\', 'stdlib\micropython\', 'stdlib\rtthread\',
    'others\test\', 'others\vg_lite_tvg\', 'others\xml\'
)
# 例外：bin_decoder 必须保留，lv_init.c 会无条件调用 lv_bin_decoder_init()
$LVGL_KEEP = @('libs\bin_decoder\')

# USER 组应该包含的文件（相对工程根）
$USER_FILES = @(
    'lcd.c', 'lcd.h',
    'touch.c', 'touch.h',
    'lv_port_disp.c', 'lv_port_disp.h',
    'lv_port_indev.c', 'lv_port_indev.h',
    'ui.c', 'ui.h',
    'ui_theme.h',
    'ui_widgets.c', 'ui_widgets.h',
    'ui_home.c', 'ui_home.h',
    'ui_ctrlcenter.c', 'ui_ctrlcenter.h',
    'ui_apps.c', 'ui_apps.h',
    'app_data.c', 'app_data.h',
    'app_input.c', 'app_input.h',
    'app_rtos_task.c', 'app_rtos_task.h',
    'app_llcc68.c', 'app_llcc68.h',
    'app_comms.c', 'app_comms.h',
    'app_lvgl.c', 'app_lvgl.h',
    'app_freertos.c',
    'lv_font_ui_16.c'
)

# CubeMX 只在启用了对应外设时才把 HAL 源文件放进工程。
# 手写的外设驱动（比如 ADC / SPI）要自己补进来，否则链接报未定义符号。
# 模块开关在 Core/Inc/stm32h7xx_hal_conf.h（HAL_xxx_MODULE_ENABLED）。
$HAL_EXTRA_FILES = @(
    'stm32h7xx_hal_adc.c',      # 摇杆用 ADC1
    'stm32h7xx_hal_adc_ex.c',   # HAL_ADCEx_Calibration_Start 在这里
    'stm32h7xx_hal_spi.c'       # LLCC68 走 SPI2
)

# FreeRTOS 组（路径相对 Middlewares\Third_Party\FreeRTOS\Source）
# 端口选 GCC\ARM_CM4F：本工程是 ARM Compiler 6(armclang)，用不了 RVDS 端口
# （那是 armcc/AC5 的，会报 __forceinline / PRESERVE8 未定义）。
# ST 官方的 NUCLEO-H743ZI FreeRTOS 例程用的也是这个端口。
$FREERTOS_FILES = @(
    'tasks.c',
    'queue.c',
    'list.c',
    'timers.c',
    'event_groups.c',
    'stream_buffer.c',
    'portable\GCC\ARM_CM4F\port.c',
    'portable\MemMang\heap_4.c',
    'CMSIS_RTOS_V2\cmsis_os2.c'
)

$EXTRA_INCLUDES = @(
    '..\LVGL\lvgl',
    '..\LVGL',
    '..\USER',
    '..\Middlewares\Third_Party\FreeRTOS\Source\include',
    '..\Middlewares\Third_Party\FreeRTOS\Source\portable\GCC\ARM_CM4F',
    '..\Middlewares\Third_Party\FreeRTOS\Source\CMSIS_RTOS_V2',
    # cmsis_os2.h 由 CMSIS 提供，ST 的 FreeRTOS 包里没有它。
    # 少了这条，cmsis_os2.c 和 lv_cmsis_rtos2.h 都会报 "cmsis_os2.h not found"。
    '..\Drivers\CMSIS\RTOS2\Include'
)
# CubeMX 生成的 "Application/User/Core" 组里没有下面这些手写文件，重新生成后要补回来
$CORE_EXTRA_FILES = @(
    'stm32h7xx_hal_timebase_tim.c'      # HAL 时基改用 TIM6（FreeRTOS 占了 SysTick）
)

$EXTRA_DEFINES  = @('LV_CONF_INCLUDE_SIMPLE')
$IRAM2_SIZE     = '0x60000'      # 顶部 0x24060000~0x2407FFFF 留给 LVGL 堆

# ============================================================ 0. 定位工程
if (-not $Uvprojx) {
    $here = Split-Path -Parent $MyInvocation.MyCommand.Path
    $root = Split-Path -Parent $here                    # tools\ 的上一级 = 工程根
    $mdk  = Join-Path $root 'MDK-ARM'
    if (-not (Test-Path $mdk)) { throw "找不到 $mdk，请用 -Uvprojx 指定工程文件" }
    $cands = Get-ChildItem $mdk -Filter '*.uvprojx' -File
    if ($cands.Count -eq 0) { throw "$mdk 下没有 .uvprojx" }
    if ($cands.Count -gt 1) { throw "$mdk 下有多个 .uvprojx，请用 -Uvprojx 指定" }
    $Uvprojx = $cands[0].FullName
}
if (-not (Test-Path -LiteralPath $Uvprojx)) { throw "找不到工程文件：$Uvprojx" }

$uvFull   = (Resolve-Path -LiteralPath $Uvprojx).Path
$projDir  = Split-Path -Parent $uvFull            # MDK-ARM\
$rootDir  = Split-Path -Parent $projDir           # 工程根
Write-Host "工程文件 : $uvFull"        -ForegroundColor Cyan
Write-Host "工程根   : $rootDir"       -ForegroundColor Cyan
if ($DryRun) { Write-Host "*** DryRun：不会写任何文件 ***" -ForegroundColor Yellow }

$report = New-Object System.Collections.Generic.List[string]
function Note($s) { $report.Add($s); Write-Host "  $s" }

# ============================================================ 1. 收集 LVGL 源文件
$lvglSrc = Join-Path $rootDir 'LVGL\lvgl\src'
if (-not (Test-Path $lvglSrc)) { throw "找不到 $lvglSrc（LVGL 源码不在预期位置）" }

$lvglFiles = Get-ChildItem -LiteralPath $lvglSrc -Recurse -Filter *.c -File | Where-Object {
    $rel = $_.FullName.Substring($lvglSrc.Length).TrimStart('\')
    foreach ($k in $LVGL_KEEP) {
        if ($rel.StartsWith($k, [StringComparison]::OrdinalIgnoreCase)) { return $true }
    }
    foreach ($e in $LVGL_EXCLUDE) {
        if ($rel.StartsWith($e, [StringComparison]::OrdinalIgnoreCase)) { return $false }
    }
    return $true
} | Sort-Object FullName

Write-Host ""
Write-Host "[1/6] LVGL 源文件：$($lvglFiles.Count) 个" -ForegroundColor Green

# ============================================================ 2. 读工程文件
$xml = [System.IO.File]::ReadAllText($uvFull, [System.Text.Encoding]::UTF8)
$eol = if ($xml -match "`r`n") { "`r`n" } else { "`n" }
$xml = $xml -replace "`r`n", "`n"

if ($xml -notmatch '<Groups>') { throw "工程文件里没有 <Groups> 节点，格式不对？" }

# ============================================================ 3. 重建 LVGL 组
$rxLvglGroup = New-Object System.Text.RegularExpressions.Regex(
    '(?s)\s*<Group>\s*<GroupName>LVGL</GroupName>.*?</Group>')
if ($rxLvglGroup.IsMatch($xml)) {
    $xml = $rxLvglGroup.Replace($xml, '', 1)
    Note "移除旧的 LVGL 组（准备重建）"
}

$sb = New-Object System.Text.StringBuilder
[void]$sb.AppendLine('      <Group>')
[void]$sb.AppendLine('        <GroupName>LVGL</GroupName>')
[void]$sb.AppendLine('        <Files>')
foreach ($f in $lvglFiles) {
    $rel = '..\LVGL\lvgl\src' + $f.FullName.Substring($lvglSrc.Length)
    [void]$sb.AppendLine('          <File>')
    [void]$sb.AppendLine("            <FileName>$($f.Name)</FileName>")
    [void]$sb.AppendLine('            <FileType>1</FileType>')
    [void]$sb.AppendLine("            <FilePath>$rel</FilePath>")
    [void]$sb.AppendLine('          </File>')
}
[void]$sb.AppendLine('        </Files>')
[void]$sb.AppendLine('      </Group>')
$lvglGroupXml = $sb.ToString()

$eval = [System.Text.RegularExpressions.MatchEvaluator]{ param($m) $m.Value + "`n" + $lvglGroupXml }
$xml = [regex]::Replace($xml, '<Groups>', $eval, 1)
Note "写入 LVGL 组：$($lvglFiles.Count) 个 .c"

# ============================================================ 4. USER 组
$rxUser = New-Object System.Text.RegularExpressions.Regex(
    '(?s)<Group>\s*<GroupName>USER</GroupName>.*?</Group>')

if ($rxUser.IsMatch($xml)) {
    $grp = $rxUser.Match($xml).Value
    $missing = @()
    foreach ($u in $USER_FILES) {
        if ($grp -notmatch [regex]::Escape("<FileName>$u</FileName>")) { $missing += $u }
    }
    if ($missing.Count -gt 0) {
        $add = ''
        foreach ($u in $missing) {
            $ft = if ($u -like '*.h') { 5 } else { 1 }
            $add += "          <File>`n            <FileName>$u</FileName>`n            <FileType>$ft</FileType>`n            <FilePath>..\USER\$u</FilePath>`n          </File>`n"
        }
        $grpNew = $grp -replace '(?s)(\s*</Files>)', ("`n" + $add + '        </Files>')
        $xml = $xml.Replace($grp, $grpNew)
        Note "USER 组补入：$($missing -join ', ')"
    } else {
        Note "USER 组已完整（$($USER_FILES.Count) 个文件）"
    }
} else {
    $add = ''
    foreach ($u in $USER_FILES) {
        $ft = if ($u -like '*.h') { 5 } else { 1 }
        $add += "          <File>`n            <FileName>$u</FileName>`n            <FileType>$ft</FileType>`n            <FilePath>..\USER\$u</FilePath>`n          </File>`n"
    }
    $grp = "      <Group>`n        <GroupName>USER</GroupName>`n        <Files>`n$add        </Files>`n      </Group>`n"
    $xml = [regex]::Replace($xml, '<Groups>', ('<Groups>' + "`n" + $grp), 1)
    Note "新建 USER 组：$($USER_FILES.Count) 个文件"
}

# ============================================================ 4b. FreeRTOS 组
$rxRtos = New-Object System.Text.RegularExpressions.Regex(
    '(?s)\s*<Group>\s*<GroupName>FreeRTOS</GroupName>.*?</Group>')
if ($rxRtos.IsMatch($xml)) {
    $xml = $rxRtos.Replace($xml, '', 1)
    Note "移除旧的 FreeRTOS 组（准备重建）"
}

$sb2 = New-Object System.Text.StringBuilder
[void]$sb2.AppendLine('      <Group>')
[void]$sb2.AppendLine('        <GroupName>FreeRTOS</GroupName>')
[void]$sb2.AppendLine('        <Files>')
foreach ($rf in $FREERTOS_FILES) {
    $file = Split-Path $rf -Leaf
    [void]$sb2.AppendLine('          <File>')
    [void]$sb2.AppendLine("            <FileName>$file</FileName>")
    [void]$sb2.AppendLine('            <FileType>1</FileType>')
    [void]$sb2.AppendLine("            <FilePath>..\Middlewares\Third_Party\FreeRTOS\Source\$rf</FilePath>")
    [void]$sb2.AppendLine('          </File>')
}
[void]$sb2.AppendLine('        </Files>')
[void]$sb2.AppendLine('      </Group>')

$eval2 = [System.Text.RegularExpressions.MatchEvaluator]{ param($m) $m.Value + "`n" + $sb2.ToString() }
$xml = [regex]::Replace($xml, '<Groups>', $eval2, 1)
Note "写入 FreeRTOS 组：$($FREERTOS_FILES.Count) 个 .c"

# ============================================================ 4c. Core 组补手写文件
$rxCore = New-Object System.Text.RegularExpressions.Regex(
    '(?s)<Group>\s*<GroupName>Application/User/Core</GroupName>.*?</Group>')
if ($rxCore.IsMatch($xml)) {
    $grp = $rxCore.Match($xml).Value
    $missing = @()
    foreach ($c in $CORE_EXTRA_FILES) {
        if ($grp -notmatch [regex]::Escape("<FileName>$c</FileName>")) { $missing += $c }
    }
    if ($missing.Count -gt 0) {
        $add = ''
        foreach ($c in $missing) {
            $add += "          <File>`n            <FileName>$c</FileName>`n            <FileType>1</FileType>`n            <FilePath>..\Core\Src\$c</FilePath>`n          </File>`n"
        }
        $grpNew = $grp -replace '(?s)(\s*</Files>)', ("`n" + $add + '        </Files>')
        $xml = $xml.Replace($grp, $grpNew)
        Note "Core 组补入：$($missing -join ', ')"
    } else {
        Note "Core 组已完整"
    }
} else {
    Note "!! 没找到 'Application/User/Core' 组，Core 手写文件请手工添加"
}

# ============================================================ 4d. HAL 组补文件
$rxHal = New-Object System.Text.RegularExpressions.Regex(
    '(?s)<Group>\s*<GroupName>Drivers/STM32H7xx_HAL_Driver</GroupName>.*?</Group>')
if ($rxHal.IsMatch($xml)) {
    $grp = $rxHal.Match($xml).Value
    $missing = @()
    foreach ($h in $HAL_EXTRA_FILES) {
        if ($grp -notmatch [regex]::Escape("<FileName>$h</FileName>")) { $missing += $h }
    }
    if ($missing.Count -gt 0) {
        $add = ''
        foreach ($h in $missing) {
            $add += "          <File>`n            <FileName>$h</FileName>`n            <FileType>1</FileType>`n            <FilePath>..\Drivers\STM32H7xx_HAL_Driver\Src\$h</FilePath>`n          </File>`n"
        }
        $grpNew = $grp -replace '(?s)(\s*</Files>)', ("`n" + $add + '        </Files>')
        $xml = $xml.Replace($grp, $grpNew)
        Note "HAL 组补入：$($missing -join ', ')"
    } else {
        Note "HAL 组已完整"
    }
} else {
    Note "!! 没找到 'Drivers/STM32H7xx_HAL_Driver' 组"
}

# ============================================================ 5. include 路径 / 宏
# 只改 C 编译器那一处（含 ../Core/Inc 的那个 IncludePath）
$rxInc = New-Object System.Text.RegularExpressions.Regex(
    '<IncludePath>([^<]*\.\./Core/Inc[^<]*)</IncludePath>')
if (-not $rxInc.IsMatch($xml)) { throw "没找到 C 编译器的 IncludePath（含 ../Core/Inc 的那条）" }

$incVal  = $rxInc.Match($xml).Groups[1].Value
$incList = $incVal -split ';' | Where-Object { $_ -ne '' }
$added   = @()
foreach ($p in $EXTRA_INCLUDES) {
    if ($incList -notcontains $p) { $incList += $p; $added += $p }
}
if ($added.Count -gt 0) {
    $xml = $rxInc.Replace($xml, ('<IncludePath>' + ($incList -join ';') + '</IncludePath>'), 1)
    Note "include 路径补入：$($added -join ' ; ')"
} else {
    Note "include 路径已完整"
}

$rxDef = New-Object System.Text.RegularExpressions.Regex('<Define>([^<]*USE_HAL_DRIVER[^<]*)</Define>')
if (-not $rxDef.IsMatch($xml)) { throw "没找到 C 编译器的 Define（含 USE_HAL_DRIVER 的那条）" }

$defVal  = $rxDef.Match($xml).Groups[1].Value
$defList = $defVal -split ',' | Where-Object { $_ -ne '' }
$addedD  = @()
foreach ($d in $EXTRA_DEFINES) {
    if ($defList -notcontains $d) { $defList += $d; $addedD += $d }
}
if ($addedD.Count -gt 0) {
    $xml = $rxDef.Replace($xml, ('<Define>' + ($defList -join ',') + '</Define>'), 1)
    Note "预定义宏补入：$($addedD -join ' , ')"
} else {
    Note "预定义宏已完整"
}

# ============================================================ 6. IRAM2 大小
# 找到 StartAddress = 0x24000000 的那一块，把它的 Size 改成 0x60000
$rxIram = New-Object System.Text.RegularExpressions.Regex(
    '(?s)(<StartAddress>0x24000000</StartAddress>\s*<Size>)([^<]*)(</Size>)')
if ($rxIram.IsMatch($xml)) {
    $cur = $rxIram.Match($xml).Groups[2].Value
    if ($cur -ne $IRAM2_SIZE) {
        $xml = $rxIram.Replace($xml, ('${1}' + $IRAM2_SIZE + '${3}'), 1)
        Note "IRAM2 (0x24000000) 大小：$cur -> $IRAM2_SIZE"
    } else {
        Note "IRAM2 大小已是 $IRAM2_SIZE"
    }
} else {
    Note "!! 没找到 0x24000000 的内存块，IRAM2 请手工确认"
}

# ============================================================ 写入
if ($DryRun) {
    Write-Host ""
    Write-Host "[DryRun] 以下内容**没有**写入：" -ForegroundColor Yellow
    $report | ForEach-Object { Write-Host "    $_" }
} else {
    $backup = "$uvFull.bak_$(Get-Date -Format 'yyyyMMdd_HHmmss')"
    Copy-Item -LiteralPath $uvFull -Destination $backup
    [System.IO.File]::WriteAllText($uvFull, ($xml -replace "`n", $eol),
                                   (New-Object System.Text.UTF8Encoding($false)))

    # 立刻验证 XML 合法性
    $chk = New-Object System.Xml.XmlDocument
    $chk.Load($uvFull)
    Write-Host ""
    Write-Host "备份     : $backup"                -ForegroundColor DarkGray
    Write-Host "uvprojx  : 已更新，XML 合法 OK"    -ForegroundColor Green
}

# ============================================================ 7. startup 栈/堆
$startup = Get-ChildItem -LiteralPath $projDir -Filter 'startup_*.s' -File -ErrorAction SilentlyContinue |
           Select-Object -First 1
if ($startup) {
    $s = [System.IO.File]::ReadAllText($startup.FullName)
    $s2 = [regex]::Replace($s, '(?m)^(Stack_Size\s+EQU\s+)0x0*400\s*$', '${1}0x2000')
    $s2 = [regex]::Replace($s2, '(?m)^(Heap_Size\s+EQU\s+)0x0*200\s*$', '${1}0x1000')
    if ($s2 -ne $s -and -not $DryRun) {
        Copy-Item -LiteralPath $startup.FullName -Destination "$($startup.FullName).bak" -Force
        [System.IO.File]::WriteAllText($startup.FullName, $s2)
        Note "startup 栈/堆：Stack 0x2000, Heap 0x1000"
    } elseif ($s2 -ne $s) {
        Note "[DryRun] startup 需要改 Stack/Heap"
    } else {
        Note "startup 栈/堆已是目标值"
    }
}

Write-Host ""
Write-Host "======================================================" -ForegroundColor Green
Write-Host "  补丁完成。接着在 Keil 里做这几件事：" -ForegroundColor Green
Write-Host "   1. Options for Target -> Target : 确认 ARM Compiler 是 AC6"   -ForegroundColor Green
Write-Host "   2. Options for Target -> Target : 确认 IRAM2 = 0x24000000 0x60000" -ForegroundColor Green
Write-Host "   3. Rebuild All（LVGL 文件多，第一次要几分钟）"              -ForegroundColor Green
Write-Host "======================================================" -ForegroundColor Green
