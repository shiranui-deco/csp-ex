# csp-ex

Extended repository based on the **Common Source Code Project (CSP)** by TAKEDA, toshiya.  
This project serves as an experimental environment for the implementation of the Phoenix eFM7PE emulator — currently being developed as part of the **Project FM Phoenix** — and aims to provide feedback based on the results achieved with eFM7PE.

## Overview
- **`baseline` branch:** Clean mirror of official CSP release archives (CP932 / original structure).
- **`main` branch:** Development branch with UTF-8 (with BOM) encoding standardization, bug fixes, and VM core improvements.

## Release Binaries & Notes
- **Target Machines:** **FM-7 / FM77AV / FM77AV40EX / PhoenixVM8 / PhoenixVM8+** (plus Additional Subsystem Card support: ASV9938, ASV99x8NEO V9938/V9958).
- **ROM Images:** Compatible ROMs (**[7032AltROMs](https://github.com/7032JP/7032AltROMs)**) are bundled in the release binaries for convenience. Full compatibility is not guaranteed; if you encounter issues, please replace them with original ROM files dumped from your own real hardware.

## Requirements
- Windows 10 / 11 (Built with Visual Studio 2017; the Microsoft Visual C++ 2015–2022 Redistributable may be required depending on your environment).

## Related Projects
- **[pnx-csp-pe](https://github.com/mikan-workshop/pnx-csp-pe):** Portable Engine fork targeting Windows, Linux, and ESP-IDF (part of the FM Phoenix Project).

## Credits & License
- Original source code: **Common Source Code Project** by TAKEDA, toshiya (https://takeda-toshiya.my.coocan.jp/)
- Compatible ROMs (bundled in release binaries): **[7032AltROMs](https://github.com/7032JP/7032AltROMs)** by 7032JP — Licensed under the **MIT License**.
- Licensed under the **GNU General Public License v2.0 or later (GPL-2.0-or-later)** in accordance with the original project.

---

# csp-ex (日本語)

TAKEDA, toshiya氏による **Common Source Code Project (CSP)** をベースとした拡張リポジトリです。  
**FM不死鳥計画**で実装中のPhoenix eFM7PEエミュレータの実装用実験環境と、eFM7PEでの成果をフィードバックすることを目的としています。

## 概要
- **`baseline` ブランチ:** 本家CSPの公式リリースアーカイブをそのまま保持する基準ブランチ（CP932 / オリジナル構成）。
- **`main` ブランチ:** ソースコードの UTF-8（BOM付き）統一、バグ修正、および仮想マシン（VM）コアの改善を行う開発ブランチ。

## 同梱内容・注意事項 (Included Binaries & Notes)
* **対象機種 (Target Machines)**: **FM-7 / FM77AV / FM77AV40EX / PhoenixVM8 / PhoenixVM8+**（増設サブシステムカード ASV9938、ASV99x8NEO V9938/V9958 対応）
* **ROMイメージについて**: 利便性のため互換ROM（7032AltROMs）をリリースバイナリに同梱しています。すべての動作を保証するものではないため、不具合がある場合は実機から吸い出したオリジナルROMに差し替えてご利用ください。

## 動作要件 (Requirements)
* Windows 10 / 11（Visual Studio 2017 でビルドしているため、環境によっては「Microsoft Visual C++ 2015–2022 再頒布可能パッケージ」が必要になる場合があります）

## 関連プロジェクト
- **[pnx-csp-pe](https://github.com/mikan-workshop/pnx-csp-pe):** Windows / Linux / ESP-IDF 向けのマルチプラットフォーム移植版（FM不死鳥計画）。

## クレジット・ライセンス
- オリジナルソースコード: **Common Source Code Project** by TAKEDA, toshiya (https://takeda-toshiya.my.coocan.jp/)
- 互換ROM（バイナリ同梱）: 7032JP氏による 7032AltROMs（MIT License に基づき同梱）
- ライセンス: オリジナルに準拠し、**GNU General Public License v2.0 or later (GPL-2.0-or-later)** のもとで公開されています。
