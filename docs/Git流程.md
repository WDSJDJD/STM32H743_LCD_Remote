# Git 工作流程

## 第一次使用（只需一次）

```bash
git config --global user.name  "你的名字"
git config --global user.email "你的邮箱"
```

## 日常提交流程

```bash
# 1. 看看改了什么
git status
git diff

# 2. 暂存改动
git add -A                    # 全部
git add USER/app_comms.c      # 或者只加指定文件

# 3. 提交（写好提交信息！）
git commit -m "修复：LoRa 带宽编码，4=125kHz"

# 4. 推送
git push
```

## 提交信息怎么写

**格式**：`类型：简短描述`

| 类型 | 用途 | 例子 |
|---|---|---|
| `新增` | 加功能 | `新增：摇杆控制平衡车` |
| `修复` | 修 bug | `修复：GetRxBufferStatus 多读一字节` |
| `重构` | 改结构不改行为 | `重构：把 LoRa 驱动拆成独立层` |
| `文档` | 只改注释/README | `文档：补充 LoRa 参数说明` |
| `调参` | 只改参数 | `调参：SF5 + 125kHz，延迟降到 126ms` |

**信息要写"为什么"，不只是"改了什么"**：

```
❌ 修复 bug
✅ 修复：LoRa 带宽编码错，4 才是 125kHz（0 是 7.8kHz）
         导致空中时间 16 倍，收发时间片撞不上
```

## 分支策略（小型项目够用）

```
main        稳定可烧录的版本
 └ dev      开发分支
    └ feat-xxx  单个功能
```

```bash
# 开发新功能
git checkout -b feat-摇杆控制
# ...改代码...
git commit -m "新增：摇杆控制平衡车"
git checkout main
git merge feat-摇杆控制
git push

# 或者更简单：直接在 main 上提交（个人项目也可以）
```

## 回滚

```bash
# 看历史
git log --oneline -10

# 撤销工作区的改动（没 add 过）
git checkout -- USER/app_comms.c

# 撤销已 add 但没 commit
git restore --staged USER/app_comms.c

# 回到某个提交（保留改动）
git reset --soft a02093e

# 回到某个提交（丢弃改动，慎用）
git reset --hard a02093e
```

## 标签（给能用的版本打标记）

```bash
git tag -a v1.0 -m "第一个能跑通遥控的版本"
git push --tags
```

## 两个仓库的关系

`STM32 with LCD`（遥控端）和 `BYSELF_STM32H743ZIT6`（被控端）是**两个独立仓库**，
但共享同一套通讯协议：

```
app_data.h     帧结构定义（两边必须一致）
app_llcc68.c   驱动（两边必须一致）
app_comms.c    状态机（两边唯一的差别是 APP_ROLE 和发送周期）
```

**改动共享文件时的流程**：

1. 在遥控端改 `app_llcc68.c` / `app_data.h`
2. 复制到被控端的 `USER/` 目录
3. **⚠️ 复制 `app_comms.h` 后必须把 `APP_ROLE` 改回 `APP_ROLE_SLAVE`**
4. 两个仓库分别 commit + push

```bash
# 遥控端
cd "STM32 with LCD"
git add -A && git commit -m "修复：xxx" && git push

# 被控端
cd "../BYSELF_STM32H743ZIT6"
git add -A && git commit -m "同步：xxx" && git push
```

## 不要提交的东西

`.gitignore` 已经排除了：

- Keil 构建产物（`.o` `.axf` `.hex` `.map` `.lnp` `.htm` `.crf` `.dep`）
- `*.uvoptx` / `*.uvguix.*`（个人编译设置）
- LVGL 的 `tests/demos/docs/examples/scripts/env_support`

**要提交的是**：`USER/` `Core/` `Drivers/` `Middlewares/` `LVGL/lvgl/src` `*.uvprojx` `README.md`

## ⚠️ 网络问题

本机 DNS 对 `github.com` 有污染，`git push` 有时会失败：

```
error: RPC failed; curl 28 Failed to connect to github.com:443
```

**解决办法**（按顺序试）：

1. **直接重试** —— 有时换个 IP 就通了
2. **开代理**（Clash / v2ray）后重试
3. **手动加 hosts 条目**（需要管理员权限）：
   ```
   C:\Windows\System32\drivers\etc\hosts
   ---
   140.82.121.3    github.com
   140.82.121.3    codeload.github.com
   185.199.108.133 raw.githubusercontent.com
   ```