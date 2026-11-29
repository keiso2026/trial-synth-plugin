# TrialSynth ― 試作用シンセプラグイン

JUCE 8 で作った、シンプルな楽器（シンセ）プラグインです。
試作用のため、問題がなければ削除する前提のプロジェクトです。

## このプラグインについて

- **名前**: TrialSynth（メーカー名: keiso）
- **オシレーター**: サイン波（Sine）／矩形波（Square）／三角波（Triangle）／ノコギリ波（Sawtooth）をコンボボックスで切り替え（Triangle／Sawtoothはv1.2で追加。波形ごとに音量感を揃えるため、Square／Sawtoothは少し抑え、Triangleは中間のレベルにしてあります）
- **エンベロープ（VCA相当）**: ADSR の縦スライダー4本
  - Attack: 0.01～5秒（初期値 0.05秒）
  - Decay: 0.01～5秒（初期値 0.20秒）
  - Sustain: 0～1（初期値 0.80）
  - Release: 0.01～5秒（初期値 0.30秒）
  - 全パラメーターとも DAW からオートメーションできます
- **MIDI入力**: 通常の楽器音源と同じように、ノートオン／オフに応じて発音します。同時発音数16音
- **ボイスモード（v1.1で追加）**: Poly（従来通り16音）／Mono（単音・ラストノート優先）をコンボボックスで切り替え
  - Monoで鍵盤を押さえたまま次の音を弾く（レガート）と、エンベロープは再トリガーせず音程だけが移ります。下に押さえている音に戻る場合も同様です
  - **Porta Time ノブ（Mono専用）**: 0～1秒（初期値 0）。レガート時の音程の滑る時間を設定します。0でポルタメントOFF（即座に音程が変わります）
  - モードを切り替えると、鳴っている音は一度すべて止まります（取り残し防止）
- **パニックボタン**: 「PANIC - All Notes Off」を押すと、鳴りっぱなしの音をすべて即座に止めます（リリースも付けずに停止）。MIDI の CC120（All Sound Off）／CC123（All Notes Off）にも反応します
- **再発音クリック対策（v1.3で修正）**: リリースの尾が鳴っている間に次の音を発音すると（Monoの再発音、Polyでボイスを使い切って古いボイスを奪うスティール時）、従来はエンベロープと位相を即リセットしていたため音の頭にプチノイズが入りました。v1.3では、鳴っている間の再発音ではエンベロープを今の音量からアタックし直し、位相もリセットせず、ベロシティの変化は約4msで滑らかに追従させます。画面右下にバージョン番号（v1.3.0）を小さく表示します
- **鳴りっぱなし対策（v1.1で修正）**: JUCE付属のADSRは発音中のパラメーター変更が想定されておらず、リリースの速さをサステイン値から計算するため、発音中にサステイン等を下げるとリリースが極端に長くなり音が止まらなく見えました。v1.1では自前のエンベロープに置き換え、リリースの速さはノートオフ時点の音量から計算するようにしました（サステイン変更の影響を受けません）
- **形式**: VST3 と AU（Audio Unit）の両方をビルドします
- **動作環境**: macOS 10.13（High Sierra）以降（Intel Mac）／ macOS 11（Big Sur）以降（Apple Silicon Mac）。ユニバーサルバイナリです。最低バージョンはビルド設定で 10.13 に固定しています（`CMAKE_OSX_DEPLOYMENT_TARGET=10.13`）

## ビルドの仕組み

このプロジェクトを GitHub に置くと、`.github/workflows/build.yml` の設定により、
GitHub の Mac（macos-15 ランナー）が自動でビルドします。
Apple Silicon / Intel 両対応のユニバーサルバイナリです。
JUCE 本体はビルド時に自動でダウンロードされるので、リポジトリにはこのプロジェクトのファイルだけを置けば大丈夫です。

## 手順

### 1. Actions でビルドを実行する

- ファイルをアップロード（main ブランチへの push）すると自動でビルドが始まります
- 手動で実行したい場合は、リポジトリの **Actions** タブ →「Build macOS plugin」→「Run workflow」を押します
- ビルドには数分〜十数分かかります。緑色のチェックマークが付けば成功です

### 2. 成果物をダウンロードする

1. Actions タブで完了した実行（run）を開きます
2. ページ下部の **Artifacts** から `TrialSynth-macOS` をダウンロードします（要GitHubログイン）
3. zip を展開すると、中に次の2つが入っています
   - `TrialSynth.vst3`
   - `TrialSynth.component`

### 3. Mac にインストールする

展開した2つを、それぞれ決まったフォルダにコピーします。

| ファイル | コピー先 |
|---|---|
| `TrialSynth.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `TrialSynth.component` | `~/Library/Audio/Plug-Ins/Components/` |

### 4. 隔離属性を外す（未署名ビルドのため必要）

ターミナルで次の2行を実行してください。

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/TrialSynth.vst3
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/TrialSynth.component
```

（自分で使う分にはこれで十分です。人に配布する場合は Apple Developer 登録と署名・公証が別途必要になります。）

### 5. DAW で確認する

1. Studio One などの DAW を起動します（起動時に新しいプラグインがスキャンされます）
2. 楽器（インストゥルメント）一覧に **TrialSynth**（keiso 製）が表示されれば成功です
3. MIDIトラックに挿して鍵盤を弾くと音が出ます。波形の切り替え、ADSRの効き、パニックボタンで音が止まることを確認してください

## プロジェクト構成

```
.
├── CMakeLists.txt            ビルド設定（JUCE 8.0.10 を自動取得、最低macOS 10.13）
├── Source/
│   ├── PluginProcessor.h/.cpp  シンセ本体（ボイス／オシレーター／ADSR／パニック処理）とパラメーター
│   └── PluginEditor.h/.cpp     画面（波形コンボボックス＋ADSRスライダー＋パニックボタン）
└── .github/workflows/
    └── build.yml             GitHub Actions の自動ビルド設定（minos確認ステップ付き）
```
