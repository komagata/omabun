# Omabun

[kanabun](https://github.com/komagata/kanabun) のカンバンを Omarchy のバーから見て、タスクを登録・変更・削除するプラグインです。

- バーのアイコンを押すと、開いているタスクが新しい順(番号の大きい順)に出ます
- アイコンの横の数字は「あなた待ち」のタスクの数です

## 使い方

| したいこと | 操作 |
|---|---|
| 登録 | プロジェクトとタイトルを書いて Enter |
| 状態を変える | 状態のボタンを押す(未着手 → 進行中 → 完了。あなた待ち → 進行中) |
| タイトルを変える | タイトルを押して書き直し、Enter(Esc でやめる) |
| 削除 | 行の右端の × を押し、「削除?」をもう一度押す |
| 閉じる | Esc |

完了にしたタスクは一覧から消えます(`kanabun ls` と同じ)。削除は元に戻せません。

## 入れ方

`kanabun` コマンドが PATH か `~/.local/bin` にあることが前提です。

```
omarchy plugin add https://github.com/komagata/omabun --enable
```

手元のチェックアウトを使うなら:

```
ln -s "$PWD" ~/.config/omarchy/plugins/io.github.komagata.omabun
omarchy plugin enable io.github.komagata.omabun
```

## 仕組み

`kanabun ls --json` を、開いている間は3秒ごと、閉じている間は30秒ごとに読みます。変更は `kanabun add` / `update` / `rm` をそのまま呼びます。ネットワークには出ません。

MIT License
