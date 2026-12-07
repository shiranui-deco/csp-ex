# Git 運用ワークフロー（csp-ex / pnx-csp-pe）

本プロジェクトは `shiranui-deco/csp-ex`（Upstream）と `mikan-workshop/pnx-csp-pe`（Origin）の2つのリポジトリを連携させて開発・運用を行います。

## 1. CSP本家のアップデート反映
本家の新しいアーカイブを入手したら、まずcsp-exの baseline を更新し、それを main ➔ pnx-csp-pe へと順番に流します。

1. **`csp-ex` の `baseline` 更新**: アーカイブを展開し、`baseline` タグを付与してプッシュ。
csp-ex の baseline に本家の最新アーカイブを取り込む

```bash
cd /f/ProgramData/git/csp-ex
git checkout baseline

# 【重要】.git フォルダ以外を一度空にしてから、本家の最新ファイルを展開する
# （本家側で削除された古いファイルを正しく追跡するため）
find . -maxdepth 1 ! -name '.git' ! -name '.' -exec rm -rf {} +
# ※ここに新しいCSPアーカイブを展開・配置する

git add -A
git commit -m "Import official CSP release (YYYY-MM-DD)"
git tag baseline-YYYYMMDD
git push origin baseline --tags
```


2. **`main` へのマージと文字コード変換**: `baseline` を `main` にマージし、UTF-8（BOM付き）へ変換。

する
```bash
git checkout main
git merge --no-edit baseline

# 新しく追加・更新された本家ソースを UTF-8 (BOM付き) に統一（res/ 等は自動除外）
python tools/convert_utf8_bom.py

git add -A
git commit -m "chore: Merge upstream CSP baseline and convert to UTF-8"
git push origin main
```


3. **`pnx-csp-pe` への同期**: `pnx-csp-pe` の `main` に `upstream/main` をマージし、リポジトリを最適化してプッシュ。

```bash
cd /f/ProgramData/git/pnx-csp-pe
git checkout main
git fetch upstream
git merge --no-edit upstream/main

# 不要な機種が復活した場合はスリム化スクリプトを再実行
python tools/slim_repo.py --execute
git add -A
git commit -m "chore: Sync upstream CSP update and slim down"
git push origin main
```


## 2. `csp-ex` での修正を `pnx-csp-pe` に反映する場合
`csp-ex` の `main` で変更をコミット＆プッシュ後、`pnx-csp-pe` 側で `upstream/main` を取り込んで同期します。
csp-ex で行った修正を、pnx-csp-pe へ取り込む手順です。

```bash
# 1. まず csp-ex 側でコミット＆プッシュ
cd /f/ProgramData/git/csp-ex
git checkout main
# （ソース修正・テスト後）
git add -A
git commit -m "fix(vm): Fix FM-7 timer interrupt bug"
git push origin main

# 2. pnx-csp-pe 側で upstream の変更をマージ
cd /f/ProgramData/git/pnx-csp-pe
git checkout main
git fetch upstream
git merge --no-edit upstream/main
git push origin main
```

## 3. `pnx-csp-pe` の改善を `csp-ex` に還元する場合
専用ブランチを作成して変更を切り出し、Upstream側へPull Requestを作成してマージ・同期を行います。
pnx-csp-pe で開発した改善を、大元の csp-ex へフィードバック（PR還元）する手順です。他機種削除などのマルチ版固有の変更を混ぜないよう、還元専用のブランチを作ります。

① pnx-csp-pe で還元用のブランチを作ってプッシュ

```bash
cd /f/ProgramData/git/pnx-csp-pe

# upstream/main（csp-exの最新）を起点に還元用ブランチを作成
git checkout -b fix/reduce-description upstream/main

# 現在の main から還元したいファイルだけを抜き出す（またはここで直接編集）
git checkout main -- source/src/vm/fm7/対象のファイル.cpp

git commit -m "fix(vm): Improve FM-7 display timing"
git push -u origin fix/reduce-description
```


② GitHub上でプルリクエスト（PR）を作成してマージ

1. GitHub の mikan-workshop/pnx-csp-pe（または shiranui-deco/csp-ex）で 「Compare & pull request」 をクリック。
2. 向きが base: shiranui-deco/csp-ex (main) ⬅ compare: mikan-workshop/pnx-csp-pe (fix/reduce-description) になっていることを確認して作成・マージ。

③ 両リポジトリのローカルを同期して作業ブランチを削除

```bash
# pnx-csp-pe 側の同期と掃除
cd /f/ProgramData/git/pnx-csp-pe
git checkout main
git fetch upstream
git merge --no-edit upstream/main
git push origin main
git branch -d fix/reduce-description
git push origin --delete fix/reduce-description

# csp-ex 側のローカルも最新化
cd /f/ProgramData/git/csp-ex
git pull origin main
```
## 4. コミットプレフィックス一覧

| プレフィックス | 意味・用途 |
| :--- | :--- |
| **`feat:`** | 新機能の追加 |
| **`fix:`** | バグ修正 |
| **`refactor:`** | 動作を変えないコード整理・抽象化 |
| **`build:`** | ビルド設定・CMake・バッチファイルの変更 |
| **`docs:`** | ドキュメントのみの変更 |
| **`chore:`** | 雑務・補助ツール・文字コード変換・スリム化 |
| **`perf:`** | パフォーマンス・速度最適化 |
