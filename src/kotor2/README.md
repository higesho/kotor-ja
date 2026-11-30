# Star Wars: Knights of the Old Republic II 日本語化 dinput8.dll のソース

Steam 版 Star Wars: Knights of the Old Republic II – The Sith Lords（Aspyr 版 swkotor2.exe 1.0.2）の文字表示を日本語にする `dinput8.dll` と、その組み立てに使う道具です。

- `src/` … dinput8.dll 本体（C）。Visual Studio 2022 の x86 ツールで `src\build.bat` を実行すると `build\dinput8.dll` ができます。`src\build.bat test` は試験用の版（`build\test\dinput8.dll`、配布しません）を作ります。`custom.c` は `tools\gen_custom.py` で作ります。
- `tools/` … Python の道具。`extract.py`・`build_units.py` で原作の文章（dialog.tlk と会話データ）を集め、`make_data.py` で訳の表を DLL に入れる形（`build\kjp_text.bin`）にまとめます。`check_chunk.py`・`check_pcfix.py`・`name_scan.py` は訳のファイルの確かめに使います。`win.py`・`test_ini.py` は試験用の起動・操作の道具で、試験用の版を使います。

- ムービーの字幕: `src/moviesub.c` が Bink の再生（BinkOpen / BinkCopyToBuffer / BinkClose）を横取りして、字幕をコマに描き込みます。字幕の表 `src/moviesub_data.h` はこのリポジトリには入っていません。`tools/movie_cards.py`・`crawl_strip.py`・`movie_asr.py` は、焼き込みの英語字幕の時間と、流れる文章・台詞の確かめに使います。

道具はゲームのフォルダの中の作業フォルダ（例: `Knights of the Old Republic II\_jp\tools`）に置いて使う前提です。

必要なもの: Python 3（Pillow、pefile、capstone）、BIZ UDPGothic（`work\fonts\BIZUDPGothic-Regular.ttf`）、訳の表（このリポジトリには入っていません）。
原作のファイル（swkotor2.exe、dialog.tlk、chitin.key など）は各自で用意してください。
