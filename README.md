# ポケモンスタジアム金銀 バトルシミュレーター
ポケモンスタジアム金銀 バトルシミュレーター / Pokémon Stadium 2 Battle Simulator

ポケモンスタジアム金銀（N64）のバトルシミュレーターです。
[バトル仕様のドキュメント](pokemon-stadium-gs-battle-mechanics/README.md)が正しいかどうかを検証するために、
ドキュメントに書かれたルールだけをもとに C++ で実装します。

このリポジトリで扱うのはシミュレーターだけです。テストケースの生成と検証は、別のプロジェクトで行います。

## 何をするものか

両者のポケモン・毎ターンの行動・乱数の結果を書いた**ケース**（`.case`）を読み、行動ごと・ターンごとの
場の状態と勝敗を**トレース**（`.trace`）として出力します。乱数の結果も入力で与えるので、同じケースからは
いつも同じトレースが得られ、ほかのシミュレーターの出力と `diff` で比べられます。

ケースとトレースの例、書式の詳細は [io_format.md](io_format.md) にあります。

## 構成

| パス | 内容 |
|---|---|
| [`io_format.md`](io_format.md) | 入出力形式の仕様 |
| [`pokemon-stadium-gs-battle-mechanics/`](pokemon-stadium-gs-battle-mechanics/README.md) | バトル仕様のドキュメント（submodule） |
| `src/` | シミュレーターのソース |
| [`INTERPRETATIONS.md`](INTERPRETATIONS.md) | ドキュメントだけでは決まらず、仮に解釈した点 |
| [`CLAUDE.md`](CLAUDE.md) | 開発の方針（Claude Code 向け） |

## 取得

ドキュメントは submodule なので、一緒に取得します。

```bash
git clone --recurse-submodules <このリポジトリの URL>
```

すでに clone してあるときは、次を実行します。

```bash
git submodule update --init
```

## ビルドと実行

C++20 に対応したコンパイラと CMake（3.16 以上）が必要です。

```bash
cmake -S . -B build
cmake --build build
./build/battle_sim 例.case > 例.trace
```

ファイルを省略すると、標準入力からケースを読みます。ケースに誤りがあれば、行番号と理由を標準エラー出力に書き、
トレースは出さずに 0 以外の終了コードで終わります。
