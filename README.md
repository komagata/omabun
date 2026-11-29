# Omabun

![Omabun の画面](docs/screenshot.png)

[kanabun](https://github.com/komagata/kanabun) のカンバンを、列に分けて見るための Omarchy 用アプリです。タスクの登録・変更・削除ができます。

- 列は 未着手 / 進行中 / あなた待ち / 完了
- どの列も新しいタスクほど上(番号の大きい順)
- 「あなた待ち」のカードには、質問の文も出ます
- 完了の列は新しい50件まで
- 3秒ごとに kanabun を読み直します

## 操作

| キー | すること |
|---|---|
| `N` / `Space` | 新しいタスク |
| `E` / `Enter` | 選んだタスクを編集(タイトルとプロジェクト) |
| `D` / `Delete` | 選んだタスクを削除(確認あり。元に戻せません) |
| `←` `↓` `↑` `→` / `H` `J` `K` `L` | タスクを選ぶ |
| `Shift` + `←` `→` | タスクを隣の列へ移す |
| `C` | 完了の列を出す・隠す |
| `R` | 読み直す |
| `?` | ショートカットの一覧 |
| `Q` | 終了 |

マウスでは、カードを別の列へドラッグすると状態が変わります。ダブルクリックで編集、右クリックでメニューが出ます。

## 入れ方

`kanabun` コマンドが PATH か `~/.local/bin` にあることが前提です。

```
bin/install
```

パッケージを作って入れます。入れたあとはアプリランチャー(`Super + Space`)に Omabun が出ます。

## 開発

```
bin/build   # build/omabun を作る
bin/test    # テスト
```

データは kanabun が持ちます。Omabun は `kanabun ls --all --json` で読み、`kanabun add` / `update` / `rm` で変えるだけです。別のデータベースで試すときは `KANABUN_DB=/path/to/test.sqlite3 build/omabun` とします。

MIT License
