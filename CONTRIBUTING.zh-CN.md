# 参与贡献：新手一步一步操作

[English](CONTRIBUTING.md) | [简体中文](CONTRIBUTING.zh-CN.md)

感谢参与 **xiaoke-esp32-launcher**。这是本仓库的贡献指南；如果要修改另一个 App，请到那个 App 的仓库提交。

## 先选你要做什么

- **发现问题、提出建议**：只做第 1 步，不需要会编程。
- **修改错别字或说明文档**：做第 1 步，再走下面的「只改文档」网页流程。
- **修改代码、修复 Bug、增加功能**：从第 1 步开始，依次做到第 8 步。
- **负责管理项目**：阅读文末「维护者操作步骤」。

第一次参与，建议从复现问题、改文档或小修复开始。大功能、新板型、公共接口、依赖升级、分区或烧录流程变更，先开 Issue，等维护者确认方向再开始大规模修改。一个 PR 只处理一件事。

## 同一类问题怎么处理

一个 PR 只处理一件事，允许同时修改解决这一问题所需的多个文件。不能只修复发现问题的第一个位置，就直接声称全部解决。

1. 先确认问题能否复现、期望行为和根因；证据不足或方案不确定时，先在 Issue 说明并与维护者确认。
2. 用编辑器的全局搜索查找相同函数、逻辑和配置，检查其他入口、板型、屏幕尺寸和语言是否也受同一根因影响。代码长得相似，不一定就是同一个问题。
3. 对确认受影响的位置统一修复；保留各板型、功能和许可证的必要差异，不改无关代码。跨仓库的问题在各仓库分别提交 PR，并互相链接对应 Issue/PR。
4. 在 PR 里列出排查范围、修复位置、影响分析、验证结果和不适用的理由。还有待修复的位置要明确记录并关联 Issue；尚未构建或实机验证的内容单独标成待验证，不能勾成通过。

几个按钮和名词：

| 名称 | 你可以这样理解 |
| --- | --- |
| Issue | 提问题或讨论方案的帖子 |
| Fork | 把官方仓库复制到你自己的 GitHub 账号 |
| Clone | 把 GitHub 仓库下载到电脑，并保留 Git 历史 |
| Branch / 分支 | 为这一次修改准备的工作区 |
| Commit | 在电脑上保存一次修改记录 |
| Push | 把电脑上的提交上传到自己的 GitHub 仓库 |
| Pull Request / PR | 请维护者审核，并把你的修改合并进官方仓库 |

## 第 1 步：先看看有没有人已经在处理

1. 登录 GitHub，打开[本项目官方仓库](https://github.com/XiaokeLabs/xiaoke-esp32-launcher)。
2. 点击 **Issues**，搜索问题关键词；再看 **Pull requests** 是否已有相同修改。
3. 已有相关 Issue，就在原帖补充信息，避免重复开帖。
4. 没有相关 Issue，点击 **New issue**，选择问题或功能建议模板；如果出现 **Get started**，点击进入。
5. 问题报告写清：板型 ID、固件版本或 commit、操作步骤、实际结果、期望结果、日志。截图或短视频有助于说明屏幕和交互问题；贴日志前删掉密码、令牌等私人信息。
6. 想自己修复，可以留言「我想处理这个问题，计划这样修改……」。小修复可以直接提交 PR，并说明原因。

### 只改文档：可以直接在网页操作

1. 在官方仓库点开要修改的 Markdown 文件，点击铅笔按钮 **Edit this file**。
2. 如果 GitHub 提示先 Fork，按提示创建自己的副本，再编辑文件。
3. 编辑后用 **Preview** 看排版，再点击 **Commit changes**；如果可以选择分支，创建一个新分支，例如 `docs/fix-readme`。
4. 按提示点击 **Propose changes / Propose file change** 或 **Compare & pull request**。如果没有出现，回到自己的 Fork，选中刚才的分支，再点击 **Contribute → Open pull request**。
5. 对照第 6 步确认 PR 的目标仓库和分支，填写说明。在测试部分写「仅文档修改，已检查预览；未运行固件测试」，再按第 7 步跟进审核。

## 第 2 步：把仓库复制到自己的账号

1. 在[官方仓库](https://github.com/XiaokeLabs/xiaoke-esp32-launcher)右上角点击 **Fork → Create fork**，Owner 选你自己。
2. 创建完成后，确认页面地址变成 `github.com/你的用户名/xiaoke-esp32-launcher`。
3. 如果以前 Fork 过，打开自己的 Fork，选择 `main`，点击 **Sync fork → Update branch** 更新。如果提示冲突，先在原 Issue 或 PR 求助，不要选择丢弃自己的修改。

普通贡献者通过 Fork 和 PR 参与，不需要申请官方仓库的写入权限。下载 ZIP 可以阅读源码，但不能代替下面的 Git 提交流程。

## 第 3 步：下载到电脑，并创建工作分支

先准备 Git、Python 3 和代码编辑器。下面命令适用于 macOS、Linux 或 Windows 的 WSL2 终端；Windows 的原生 ESP-IDF 安装按官方指南操作。构建和测试还需要后面的开发工具。

在电脑上选择一个存放项目的文件夹，从该文件夹打开终端。下面命令逐行执行，只复制代码框内的命令。把 `YOUR-USERNAME` 替换成你自己的 GitHub 用户名，不是 `XiaokeLabs`。

```bash
git clone https://github.com/YOUR-USERNAME/xiaoke-esp32-launcher.git
cd xiaoke-esp32-launcher
git remote add upstream https://github.com/XiaokeLabs/xiaoke-esp32-launcher.git
git switch -c fix/my-first-change
```

`origin` 指向你自己的 Fork，`upstream` 指向官方仓库。`fix/my-first-change` 是本次分支名，后续命令继续使用这个名字；下次做另一件事时换一个新名字。

如果已经下载过仓库，不要重复 Clone 或 `remote add`。先用 `git remote -v` 确认地址，再按第 8 步更新 `main` 并创建新分支；有未提交修改时，先提交到原来的工作分支。

### 已经改过代码，还没提交 PR 怎么办

保留当前文件，不必重新下载或覆盖代码。在当前项目目录先执行 `git status` 和 `git remote -v`，看清修改与远端地址。

- 当前还在 `main` 上修改：执行 `git switch -c fix/my-first-change` 创建工作分支，已有修改会保留；如果已经在自己的工作分支，就继续使用它，不要重复创建。
- `origin` 已经指向自己的 Fork：保持原地址。如果指向官方仓库，先完成第 2 步 Fork，再把下面的 `YOUR-USERNAME` 换成自己的用户名，执行：

```bash
git remote set-url origin https://github.com/YOUR-USERNAME/xiaoke-esp32-launcher.git
```

再检查 `git remote -v`：`origin` 应是自己的 Fork，`upstream` 应是官方仓库。只有缺少 `upstream` 时，才执行前面的 `git remote add upstream`。然后从第 4、5 步继续，后面的分支名换成你实际使用的名字。如果已有提交留在 `main`，也先创建工作分支保留它们；下次同步 `main` 遇到分叉时先求助，不要强制覆盖。

## 第 4 步：修改文件并验证

在编辑器里打开刚下载的项目文件夹。先阅读 [README](README.zh-CN.md)；修改与本次问题有关的文件，同时更新受影响的文档或测试。

### 4.1 先跑主机测试（不需要 ESP-IDF 或开发板）

准备 Python 3、Make 和 C/C++ 编译器（Clang 或 GCC），在本项目根目录运行：

```bash
./host_test/run.sh
```

命令正常结束才算本地测试完成，记录结果；缺少工具时先安装，不要直接把 PR 测试项勾成通过。

### 4.2 改了固件，再按板型构建

1. 按 [ESP-IDF 安装指南](https://docs.espressif.com/projects/esp-idf/zh_CN/latest/esp32s3/get-started/)安装系统依赖。SDK 以 [`contracts/sdk-lock.json`](contracts/sdk-lock.json)的版本和 commit 为准；保留官方版本标签，按指南初始化子模块、安装工具并激活 SDK 环境。不要随意升级 SDK 或修改锁文件绕过检查。
2. 回到本项目根目录，列出可用板型：

```bash
python3 scripts/build_board.py --list
```

3. 复制与你的硬件一致的精确板型 ID，替换下面的 `YOUR-BOARD-ID`，然后构建：

```bash
python3 scripts/build_board.py YOUR-BOARD-ID
```

4. 发布版本、语言和主题参数按 [README](README.zh-CN.md)选择；记录构建命令、板型和结果。实机测试前，按 README 区分更新包和完整恢复包；完整恢复会清除应用和配置。不要对还要保留应用的设备直接运行 `idf.py flash`。

### 4.3 Core 的专门要求

- 本仓只做基座固件，不要把游戏或 App demo 放进本仓。
- 新板型在 `main/boards/` 增加目录，并接好 Kconfig、CMake 和现有板型契约。
- 引脚或烧录流程变化时同步更新 `docs/`。
- 修改设备 UI 文案时，编辑 `i18n/locales/*.json` 的 `device` 段，再执行：

```bash
./i18n/sync.sh
```

没有开发板也可以贡献文档和主机测试。主机测试通过不代表实机已经验证；在 PR 里如实写「未实机测试」，让维护者安排后续验证。仅修改文档可以说明原因后跳过本地固件测试；固件逻辑修改应完成相关主机测试和受影响板型构建，缺少环境时先提交 **Draft PR** 说明阻碍。

## 第 5 步：保存修改，并上传到自己的 Fork

先查看改了什么：

```bash
git status
git diff
```

确认只包含本次修改。不要提交 `sdkconfig`、`build/`、`dist/`、`.env`、密钥、密码或本机缓存；固件发布产物按维护者发布流程处理。项目明确维护的 `sdkconfig.defaults*` 不属于这里禁止提交的本机 `sdkconfig`。

第一次用 Git 提交时，在当前仓库设置作者信息。下面两项要替换成你的名字和 GitHub **Settings → Emails** 页面里的邮箱；也可以使用那里提供的 `noreply` 隐私邮箱：

```bash
git config user.name "YOUR-NAME"
git config user.email "YOUR-EMAIL"
```

逐个暂存本次改过的文件。下面以 `README.zh-CN.md` 为例，改了其他文件就替换成实际路径；多个文件可以多次执行 `git add`：

```bash
git add README.zh-CN.md
git diff --cached
git commit -m "docs: clarify setup instructions"
git push -u origin fix/my-first-change
```

代码修改的提交说明换成实际内容，例如 `fix: correct touch button response`。`git diff --cached` 显示真正要提交的内容；如果误暂存某个文件，运行 `git restore --staged 文件路径`，会保留电脑里的修改。

Push 如果提示登录，按 Git 的浏览器授权或 GitHub 官方认证流程完成。GitHub 账号密码不能直接作为 HTTPS Git 密码；不要把令牌写进源码或贴到 Issue。

## 第 6 步：提交 PR，请维护者审核

1. 打开你自己的 Fork，选中 `fix/my-first-change`，点击 **Contribute → Open pull request**；也可能直接看到 **Compare & pull request**。
2. 检查比较方向：
   - **base repository**：`XiaokeLabs/xiaoke-esp32-launcher`，**base**：`main`。
   - **head repository**：`你的用户名/xiaoke-esp32-launcher`，**compare**：`fix/my-first-change`。
   - 如果仓库使用了其他默认分支，以仓库实际默认分支为准。
3. 标题说明本次解决什么问题，例如「修复触摸按钮点击无响应」。
4. 按自动出现的 PR 模板填写：关联 Issue、原问题、改动内容、受影响板型、测试命令和结果、实机结果、尚未验证的内容。只勾选确实做过的检查。
5. 需要时附截图或日志，先删掉私人信息。确认底部文件差异里只有本次修改。
6. 做完并准备审核，点击 **Create pull request**；尚未完成或需要协助，使用按钮旁的下拉菜单选择 **Create draft pull request**。

如果先创建了 Draft PR，完成修改和验证后，在 PR 页面点击 **Ready for review**，才进入正式待审核状态；Draft 状态不能合并。

例如在描述中写「关联 #123；修复……；已运行……，结果通过；板型……；未实机测试」。只有 PR 确实解决该 Issue 时，才写 `Closes #123`；合并后该 Issue 会自动关闭。

## 第 7 步：看检查结果，根据意见继续修改

1. 打开 PR 的 **Checks** 或底部检查区域。绿色表示对应自动检查通过，红色表示失败，等待状态表示还没完成；检查通过仍需要人工审核。
2. 失败时点进失败的任务，展开日志，从第一处相关错误开始排查。不明白就贴去除私人信息后的错误，并说明你已经尝试了什么。需要维护者批准运行的 Fork 工作流，由维护者处理。
3. 维护者会在 **Files changed** 或对话里留言。看到 **Request changes**，按意见修改；不理解时在原评论下询问。
4. 在电脑上继续修改**同一个分支**，重新验证，再执行：

```bash
git add README.zh-CN.md
git diff --cached
git commit -m "docs: address review feedback"
git push
```

同样把示例文件路径和提交说明换成实际内容。原 PR 会自动更新，不需要再开一个 PR。逐条回复处理结果，处理完成后可点击 **Re-request review** 请维护者再看一次。

如果 PR 提示 **conflicts**，表示官方代码与你的分支改到了相同位置。先确认 `git status` 没有未提交修改，再在本次工作分支执行：

```bash
git fetch upstream
git merge --no-edit upstream/main
```

出现冲突时，打开 Git 提示的文件，和维护者确认应保留的内容，删除 `<<<<<<<`、`=======`、`>>>>>>>` 冲突标记。逐个 `git add 文件路径`，运行 `git commit -m "Merge upstream/main into working branch"` 保存合并，再重新测试并 `git push`。如果尚未解决、想先退出这次合并，用 `git merge --abort` 回到合并前；不确定怎么选就求助，不要用强制推送或覆盖来猜。

## 第 8 步：合并之后，准备下一次贡献

只有维护者或有合并权限的人才能把 PR 合并进官方仓库。维护者可能要求调整，也可能因为方向、兼容性或维护成本关闭 PR，并说明原因；提交 PR 不代表一定会被接受。

看到 PR 状态为 **Merged**，说明修改已经进入目标分支。它不代表已经发布固件、上架商城或自动更新到设备。

下一次贡献前，先确认原来的工作已经提交，`git status` 没有未提交修改，再更新电脑和自己 Fork 的 `main`：

```bash
git switch main
git fetch upstream
git merge --ff-only upstream/main
git push origin main
git switch -c fix/another-change
```

最后一行换成本次新任务的分支名。如果更新失败，先看报错并求助，保留自己的提交，不要使用 `reset --hard` 或 `push --force` 来覆盖。使用默认 Squash 合并方式时，下次任务从更新后的 `main` 新建分支，不要继续在已经合并的旧分支上开发。

## 维护者操作步骤（项目发起者看这里）

### A. 一次性设置主分支保护

下面是需要在 GitHub 实际执行的设置；阅读本文件不会自动启用保护。每个仓库分别设置，需要仓库管理员权限。

1. 在官方仓库打开 **Settings → Branches**。在 **Branch protection rules** 处点击 **Add rule / Add classic branch protection rule**。
2. **Branch name pattern** 填 `main`，勾选 **Require a pull request before merging**。
3. 勾选 **Require status checks to pass before merging**。先让本仓库的 PR 工作流实际运行一次，再从列表选择对应的主机测试检查（当前工作流是 `Host tests`，job 是 `host-test`，以 GitHub 实际显示的检查名称为准）。如果尚无检查可选，先让工作流运行，不要把空列表当成已经要求测试通过。
4. 勾选 **Require conversation resolution before merging**；保持 **Allow force pushes** 和 **Allow deletions** 未勾选。
5. 只有自己维护时，先不勾选 **Require approvals**；有另一位长期维护者后，再要求至少 1 个批准，并考虑启用新提交后撤销旧批准。PR 作者不能批准自己的 PR。
6. 若准备用 Squash 合并，在 **Settings → General → Pull Requests** 确认已勾选 **Allow squash merging**。结合自己的管理方式决定是否启用 **Do not allow bypassing the above settings**，让管理员也遵守规则。点击 **Create / Save changes** 保存，回到设置页确认规则存在。

普通贡献者使用 Fork；仓库写入权限只交给长期合作的维护者。自动测试只证明对应测试通过，主机测试不能代替所有板型构建和实机验证。

### B. 每次收到 PR 后

1. 打开 **Pull requests**，阅读问题、关联 Issue、影响范围和测试结果；方向不合适时先解释原因。
2. 在 **Files changed** 逐个看差异，确认没有无关改动、凭据或发布产物。合并前核对「同一类问题怎么处理」中的排查范围和未完成项；有未修复位置时，保留关联 Issue 并说明本 PR 的实际范围，不把局部修复描述为全部闭环。涉及工作流或构建脚本时，先看清执行内容，再决定是否批准运行；无关的部分请作者拆成另一个 PR。
3. 检查自动测试；按改动范围复核受影响板型的构建结果。屏幕、触摸、按键、音频、安装或升级流程等改动，安排对应实机验证并记录结果。
4. 需要修改，在 **Review changes → Request changes** 中写清具体文件、问题和期望。等作者更新原分支后，重新检查新增改动和测试。
5. 可以接受，在 **Review changes → Approve** 中确认（自己的 PR 跳过自我批准）；确认必需检查和讨论都已处理，再从合并按钮菜单选择 **Squash and merge → Confirm squash and merge**。先确认仓库允许这种合并方式，并保留贡献者署名。
6. 暂不接受，说明原因并 **Close pull request**；Issue 是否保留，按问题是否仍存在决定。合并完成也要确认相关 Issue 的状态。

### C. 合并后如何发布

1. 从包含本次合并的官方 `main` 确定发布 commit，按本仓库流程构建并验证。工作区有其他任务时，先保存到其工作分支或使用单独的干净发布目录。
2. 按现有版本规则准备下一版本，记录修复内容、支持板型、已知限制和贡献者。不要把示例版本号原样当成发布版本。
3. 在 GitHub **Releases → Draft a new release** 中选择或创建版本标签，确认目标是已验证的 commit，填写说明并附对应固件、元数据和校验文件。先 **Save draft** 核对，再 **Publish release**；尚不稳定的版本标为 **pre-release**。
4. Core 的更新包与首装/恢复包用途不同，按[发布步骤](README.zh-CN.md#发布到-xiaokeclick)选择对应的 BIN。在线更新选合并包 `base.bin`，完整恢复选 `factory/full.bin`，并注明完整恢复会清除设备数据。
5. 发布后发现回归，开 Issue 记录版本、板型和现象；准备修复 PR 或回退 PR，测试通过后发布修复版本，不用强制改写 `main` 来回退。

## 许可证与资料来源

贡献内容以 **MIT**（[LICENSE](LICENSE)）授权。提交前确认你有权贡献这些内容；引入第三方代码、字体、图片或音频时，保留来源和许可，并按本仓库要求更新 `NOTICE`、`THIRD_PARTY.md` 或 `licenses/`。不要因为本仓库的主许可证就移除上游组件自己的许可声明。

GitHub 按钮可能随界面更新而变化，可参考官方说明：[贡献流程](https://docs.github.com/en/get-started/exploring-projects-on-github/contributing-to-a-project)、[同步 Fork](https://docs.github.com/en/pull-requests/how-tos/work-with-forks/syncing-a-fork)、[主分支保护](https://docs.github.com/en/repositories/configuring-branches-and-merges-in-your-repository/managing-protected-branches/managing-a-branch-protection-rule)、[发布版本](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository)。
