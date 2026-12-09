# Contributing: a step-by-step guide for beginners

[English](CONTRIBUTING.md) | [简体中文](CONTRIBUTING.zh-CN.md)

Thanks for contributing to **xiaoke-esp32-launcher**. This guide applies to this repository. Submit changes for another app to that app's repository.

## Choose what you want to do

- **Report a problem or suggest an improvement:** follow step 1. No coding required.
- **Fix a typo or improve documentation:** follow step 1, then the browser-only documentation route below.
- **Change code, fix a bug, or add a feature:** follow steps 1–8 in order.
- **Maintain the project:** see the maintainer instructions near the end.

For a first contribution, start with a reproduction, documentation, or a small fix. Open an issue and wait for agreement on the direction before starting a large feature, new board, public interface change, dependency upgrade, or partition/flashing change. Keep each PR focused on one concern.

## Handle the same underlying problem consistently

One concern per PR can include all files needed to solve that concern. Fixing the first reported location is not enough evidence that every affected location is resolved.

1. Confirm reproduction, expected behavior, and the underlying cause. If evidence or the approach is uncertain, discuss it with a maintainer in the issue first.
2. Use your editor's project-wide search to inspect the same functions, logic, and configuration in other entry points, boards, screen sizes, and languages. Similar-looking code does not necessarily have the same defect.
3. Fix all confirmed affected locations while preserving necessary board, feature, and license differences. Keep unrelated code out of scope. For multiple repositories, open a PR in each and cross-link the issues/PRs.
4. List the inspected scope, fix locations, impact, validation, and reasons for exclusions in the PR. Track any remaining fixes explicitly in linked issues. Mark unbuilt or untested hardware cases as unverified, not passed.

| Term | Meaning |
| --- | --- |
| Issue | A thread to report a problem or discuss an idea |
| Fork | A copy of the official repository under your GitHub account |
| Clone | Download the repository to your computer, including its Git history |
| Branch | A separate line of work for this change |
| Commit | Save a recorded change on your computer |
| Push | Upload commits to your repository on GitHub |
| Pull request / PR | Ask maintainers to review and merge your changes into the official repository |

## Step 1: check whether someone is already working on it

1. Sign in to GitHub and open [the official repository](https://github.com/XiaokeLabs/xiaoke-esp32-launcher).
2. Search **Issues** for relevant keywords. Check **Pull requests** for an existing change too.
3. If a related issue exists, add useful information there instead of opening a duplicate.
4. Otherwise, click **New issue** and choose a bug or feature template; click **Get started** if shown.
5. Include the board ID, firmware version or commit, reproduction steps, actual and expected results, and logs. Screenshots or short videos help explain display and interaction problems. Remove passwords, tokens, and other private information before posting logs.
6. If you want to implement a fix, comment with your proposed approach. A small fix can go directly to a PR with an explanation.

### Documentation only: use the browser

1. Open the Markdown file in the official repository and click the pencil button, **Edit this file**.
2. If GitHub asks you to fork first, create your copy and continue editing.
3. Check **Preview**, then click **Commit changes**. If offered a branch choice, create a new branch such as `docs/fix-readme`.
4. Follow **Propose changes / Propose file change** or **Compare & pull request**. If neither appears, open your fork, select your new branch, and choose **Contribute → Open pull request**.
5. Confirm the target repository and branch as described in step 6. Explain the change and write “Documentation only; preview checked; firmware tests not run” in the testing section. Follow step 7 for review.

## Step 2: copy the repository to your account

1. In [the official repository](https://github.com/XiaokeLabs/xiaoke-esp32-launcher), click **Fork → Create fork** and select yourself as Owner.
2. Check that the resulting address is `github.com/YOUR-USERNAME/xiaoke-esp32-launcher`.
3. If you already have a fork, open it, select `main`, and use **Sync fork → Update branch**. If GitHub reports conflicts, ask for help in the relevant issue or PR before discarding any work.

Contributors use forks and PRs; write access to the official repository is not needed. A ZIP download is useful for reading code but does not replace the Git submission workflow below.

## Step 3: download your fork and create a working branch

Install Git, Python 3, and a code editor. The commands below use a macOS, Linux, or Windows WSL2 terminal. For a native Windows ESP-IDF installation, follow the official setup instructions. Building and testing also need the tools described in step 4.

Choose a folder for projects and open a terminal there. Run commands one line at a time, copying only the commands inside each code block. Replace `YOUR-USERNAME` with your own GitHub username, not `XiaokeLabs`.

```bash
git clone https://github.com/YOUR-USERNAME/xiaoke-esp32-launcher.git
cd xiaoke-esp32-launcher
git remote add upstream https://github.com/XiaokeLabs/xiaoke-esp32-launcher.git
git switch -c fix/my-first-change
```

`origin` points to your fork; `upstream` points to the official repository. Keep using `fix/my-first-change` for this contribution. Use a different branch name for the next task.

If you already cloned the repository, do not clone or add the same remote again. Check `git remote -v`, then follow step 8 to update `main` and create a new branch. Commit unfinished changes on their existing working branch first.

### Already edited code before opening a PR?

Keep your files; you do not need to download or overwrite the project again. Run `git status` and `git remote -v` in the current project to inspect your work and remotes.

- If you edited on `main`, run `git switch -c fix/my-first-change` to preserve the work on a new branch. If you already have a working branch, keep using it instead of creating it again.
- Keep `origin` if it already points to your fork. If it points to the official repository, create your fork in step 2, replace `YOUR-USERNAME` below, and run:

```bash
git remote set-url origin https://github.com/YOUR-USERNAME/xiaoke-esp32-launcher.git
```

Recheck `git remote -v`: `origin` should be your fork and `upstream` the official repository. Run the earlier `git remote add upstream` only if that remote is missing. Continue at steps 4–5 using your actual branch name in later commands. If you already committed on `main`, creating the working branch preserves those commits too; ask for help if a later sync reports divergent `main` histories instead of force-overwriting them.

## Step 4: edit files and verify the change

Open the cloned project folder in your editor and read the [README](README.md). Edit the files needed for the issue and update affected documentation or tests.

### 4.1 Run host tests first (no ESP-IDF or board required)

Install Python 3, Make, and C/C++ compilers (Clang or GCC). From this project's root, run:

```bash
./host_test/run.sh
```

Record the result after a successful exit. Install any missing tools before retrying; do not mark tests as passed without running them.

### 4.2 Build affected boards when firmware changes

1. Follow the [ESP-IDF installation guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/get-started/) for system dependencies. Use the version and commit in [`contracts/sdk-lock.json`](contracts/sdk-lock.json), retain official version tags, and follow the guide to initialize submodules, install tools, and activate the SDK environment. Do not change the SDK pin to bypass verification.
2. Return to this project's root and list board IDs:

```bash
python3 scripts/build_board.py --list
```

3. Replace `YOUR-BOARD-ID` below with the exact ID matching your hardware, then build:

```bash
python3 scripts/build_board.py YOUR-BOARD-ID
```

4. Follow the [README](README.md) for release-version, language, and theme options. Record commands, boards, and results. Before device testing, distinguish update packages from full recovery packages: full recovery erases apps and settings. Do not run `idf.py flash` on a device whose apps must be preserved.

### 4.3 Core-specific requirements

- This repository is for base firmware only; keep games and app demos in their own repositories.
- Add new boards under `main/boards/` and connect Kconfig, CMake, and the existing board contracts.
- Update `docs/` when changing pinouts or flashing flows.
- For device UI strings, edit the `device` section in `i18n/locales/*.json`, then run:

```bash
./i18n/sync.sh
```

You can contribute documentation and host tests without a board. Passing host tests does not mean the firmware was tested on a device. Write “Not tested on hardware” in the PR when appropriate so a maintainer can arrange verification. Documentation-only changes can skip local firmware tests with an explanation. Firmware logic changes should include relevant host tests and affected-board builds; if the environment is unavailable, open a **Draft PR** and explain the blocker.

## Step 5: save the change and upload it to your fork

Check what changed:

```bash
git status
git diff
```

Include only this contribution. Do not commit local `sdkconfig`, `build/`, `dist/`, `.env`, keys, passwords, or machine-specific caches. Handle firmware artifacts through the release process. Intentionally maintained `sdkconfig.defaults*` files are different from the local `sdkconfig` excluded here.

For your first Git commit, set your author information in this repository. Replace both values below with your name and an email from GitHub **Settings → Emails**; you can use the `noreply` privacy address shown there:

```bash
git config user.name "YOUR-NAME"
git config user.email "YOUR-EMAIL"
```

Stage changed files individually. This example uses `README.zh-CN.md`; replace it with the actual file you changed. Repeat `git add` for other relevant files:

```bash
git add README.zh-CN.md
git diff --cached
git commit -m "docs: clarify setup instructions"
git push -u origin fix/my-first-change
```

Use a suitable commit message for a code change, for example `fix: correct touch button response`. `git diff --cached` shows exactly what will be committed. To unstage a file accidentally included, run `git restore --staged FILE-PATH`; this preserves your edits.

If Push asks you to authenticate, follow Git's browser authorization or GitHub's official authentication instructions. An account password cannot be used directly as an HTTPS Git password. Keep tokens out of source files and issue comments.

## Step 6: open a PR for review

1. Open your fork, select `fix/my-first-change`, and choose **Contribute → Open pull request**, or use the **Compare & pull request** banner.
2. Check the direction:
   - **base repository:** `XiaokeLabs/xiaoke-esp32-launcher`; **base:** `main`.
   - **head repository:** `YOUR-USERNAME/xiaoke-esp32-launcher`; **compare:** `fix/my-first-change`.
   - If this repository uses another default branch, use that branch instead.
3. Give the PR a title describing the problem it solves, such as “Fix unresponsive touch button”.
4. Complete the PR template: related issue, original problem, changes, affected boards, test commands and results, device results, and anything still unverified. Check only items you actually completed.
5. Attach useful screenshots or logs after removing private information. Check that the file diff contains only the intended change.
6. Click **Create pull request** when ready for review. For unfinished work or help with an environment problem, use the button's dropdown and select **Create draft pull request**.

If you opened a draft, finish editing and validation, then click **Ready for review** on the PR page to request formal review. Draft PRs cannot be merged.

For example: “Related to #123; fixes …; ran … successfully; board …; not tested on hardware.” Use `Closes #123` only when this PR actually resolves that issue; merging it will close the issue automatically.

## Step 7: check results and respond to review

1. Open the PR's **Checks** or the checks section near the bottom. Green means that check passed, red means it failed, and pending means it has not finished. Passing checks still require human review.
2. Open a failed job, expand its logs, and start with the first relevant error. If you need help, share the redacted error and what you tried. Maintainers handle approval when a fork workflow requires permission to run.
3. Read comments in **Files changed** and the conversation. **Request changes** means edits are needed; ask in the original comment if the feedback is unclear.
4. Continue on **the same working branch**, edit and verify, then run:

```bash
git add README.zh-CN.md
git diff --cached
git commit -m "docs: address review feedback"
git push
```

Replace the example path and message with the actual change. The existing PR updates automatically; do not open a second PR for the same review. Reply to each comment with the result and use **Re-request review** when ready, if available.

If the PR reports **conflicts**, your branch and the official repository changed overlapping content. First make sure `git status` shows no uncommitted changes, then run these commands on your working branch:

```bash
git fetch upstream
git merge --no-edit upstream/main
```

Open the files Git reports, agree with the maintainer on the intended content, and remove the `<<<<<<<`, `=======`, and `>>>>>>>` markers. Stage each resolved file with `git add FILE-PATH`, run `git commit -m "Merge upstream/main into working branch"` to save the merge, rerun tests, and `git push`. To leave an unresolved merge and return to the pre-merge state, use `git merge --abort`. Ask for help rather than guessing with a force push or an overwrite.

## Step 8: after merge, prepare your next contribution

Only maintainers or people with merge permissions can merge into the official repository. A maintainer may request revisions or close a PR with an explanation about project direction, compatibility, or maintenance cost. Submission does not guarantee acceptance.

**Merged** means the change entered the target branch. It does not mean a firmware release, store publication, or device update has happened.

Before starting another contribution, finish committing your previous work and make sure `git status` shows no uncommitted changes. Update both your local and forked `main`:

```bash
git switch main
git fetch upstream
git merge --ff-only upstream/main
git push origin main
git switch -c fix/another-change
```

Use a fresh task name in the last line. If updating fails, keep your commits and ask for help; do not overwrite them with `reset --hard` or `push --force`. With the recommended squash merge workflow, start the next task from updated `main` instead of continuing on the previously merged branch.

## Maintainer instructions

### A. Set up protection for the default branch once

These are settings to apply on GitHub; this document does not enable them. Configure each repository separately using repository administrator permissions.

1. Open **Settings → Branches** in the official repository. Under **Branch protection rules**, choose **Add rule / Add classic branch protection rule**.
2. Set **Branch name pattern** to `main` and enable **Require a pull request before merging**.
3. Enable **Require status checks to pass before merging**. Let this repository's PR workflow run once, then select its host-test check from the list. The current workflow is `Host tests` and its job is `host-test`; use the check name actually displayed by GitHub. If no check is selectable, run the workflow first. An empty required-check list does not enforce passing tests.
4. Enable **Require conversation resolution before merging**. Leave **Allow force pushes** and **Allow deletions** disabled.
5. If you are the only maintainer, leave **Require approvals** disabled initially. With another regular maintainer, require at least one approval and consider dismissing stale approvals after new commits. A PR author cannot approve their own PR.
6. If using squash merges, enable **Allow squash merging** under **Settings → General → Pull Requests**. Decide whether to apply the rules to administrators with **Do not allow bypassing the above settings**. Click **Create / Save changes** and confirm the saved rule appears.

Use forks for ordinary contributors; grant write access to established maintainers. Automated checks only cover their actual test scope. Host tests do not replace affected-board builds and device verification.

### B. Review each PR

1. Open **Pull requests** and read the problem, related issue, scope, and validation. Explain early if the direction does not fit the project.
2. Inspect every file under **Files changed** for unrelated edits, credentials, or release artifacts. Before merging, check the same-cause scope and unfinished work; keep linked issues for unresolved locations and describe a partial fix accurately. Review workflow and build-script changes before approving their execution. Ask for unrelated work to be split into another PR.
3. Review automated checks and build evidence for affected boards. Arrange and record hardware verification for display, touch, buttons, audio, installation, or upgrade changes as relevant.
4. If revisions are needed, use **Review changes → Request changes** and identify the file, problem, and expected behavior. Recheck new commits and tests when the author updates the branch.
5. When acceptable, use **Review changes → Approve** (skip self-approval for your own PR). Confirm required checks and conversations are satisfied, then choose **Squash and merge → Confirm squash and merge** from the merge menu. Ensure the repository allows squash merging and preserve contributor attribution.
6. If declining, explain why and use **Close pull request**. Keep or close the related issue based on whether the problem remains. Check issue status after merging too.

### C. Publish after merging

1. Choose the release commit from official `main` including the merged change; build and verify using this repository's process. Save unrelated work on its own branch or use a separate clean release checkout.
2. Prepare the next version under the existing versioning rules. Record fixes, supported boards, known limits, and contributors. Do not copy an example version number as the next release.
3. Open GitHub **Releases → Draft a new release**. Select or create the version tag and confirm it targets the verified commit. Add release notes and the matching firmware, metadata, and checksum files. Use **Save draft** to review, then **Publish release**. Mark unstable versions as **pre-release**.
4. Core update and first-install/recovery packages serve different purposes. Follow the [publishing steps](README.md#publish-on-xiaokeclick). Choose the merged `base.bin` for OTA and `factory/full.bin` for full recovery. Label full recovery as erasing device data.
5. If a regression appears, open an issue with the affected version, board, and symptoms. Prepare a fix or revert PR, validate it, and publish a corrected release rather than force-rewriting `main`.

## License and references

Contributions are licensed under **MIT** ([LICENSE](LICENSE)). Submit only material you have the right to contribute. Preserve third-party code and asset sources and licenses; update `NOTICE`, `THIRD_PARTY.md`, or `licenses/` as appropriate. The repository's main license does not remove individual upstream components' license notices.

GitHub button labels may change. Official references: [contribution workflow](https://docs.github.com/en/get-started/exploring-projects-on-github/contributing-to-a-project), [syncing a fork](https://docs.github.com/en/pull-requests/how-tos/work-with-forks/syncing-a-fork), [branch protection](https://docs.github.com/en/repositories/configuring-branches-and-merges-in-your-repository/managing-protected-branches/managing-a-branch-protection-rule), and [releases](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository).
