# 《基因熔爐 1：突變》繁體中文化

**Geneforge 1 - Mutagen** 的非官方繁體中文化。

- 劇情、對話、物品、技能、說明文件、地名、介面文字和含文字的介面圖片都已翻成中文
- 解壓縮後複製貼上就能玩，不用另外安裝程式
- 適用 **Steam 版（遊戲版本 1.0.4）**，GOG 版目前不支援

## 下載

- **GitHub**：到右側的 **Releases**，在 **Assets** 底下下載 `Geneforge1_Mutagen_zh-TW_vX.X.zip`（不要下載下面的「Source code」，那是 GitHub 自動附的原始碼，不是中文化檔案）
- **Google Drive**：[v1.0 下載連結](https://drive.google.com/file/d/1Qzb6DdBOCT2TStYmLCAE96GVwH4Sv58B/view?usp=sharing)

**請只從以上管道下載。** 他人轉傳的檔案可能被修改過，本中文化不對其負責。

## 安裝

1. 在 Steam 收藏庫對遊戲按右鍵 →「管理」→「瀏覽本機檔案」，打開遊戲資料夾（裡面看得到 `Geneforge Mutagen.exe`）。
2. 把壓縮檔解開後的**所有檔案和資料夾**複製，貼到遊戲資料夾（「請先讀我.txt」和「SHA256.txt」一起貼過去也沒關係）。
3. 出現「取代或略過檔案」時，選「取代目的地中的檔案」。
4. 直接開遊戲。

## 移除（換回英文）

Steam 收藏庫對遊戲按右鍵 →「內容」→「已安裝的檔案」→「驗證遊戲檔案完整性」，Steam 會把原版檔案換回來。多出來的 `SDL2_real.dll`、`zh_exe_text.txt`、`zh_poc_log.txt` 不影響英文版，可留可刪。

## 翻譯方式

本中文化的譯文由 AI 翻譯：**Anthropic 的 Claude Opus 5.5（`claude-opus-5-5`），透過 Claude Code 執行**。

- 翻譯時附上語境（說話者、地圖、前後句），並以術語表統一譯名
- 部分短句曾以 Google 翻譯產生參考草稿，最終譯文全部經 AI 重新翻譯
- 由人工實機遊玩檢查，修正譯名、用字與顯示問題
- 中文顯示程式（`SDL2.dll`）同樣在 AI 協助下撰寫

譯文仍可能有不通順或誤譯之處，歡迎回報。

## 運作方式與防毒軟體

遊戲本身不支援中文，所以本中文化附了一個 `SDL2.dll`。遊戲啟動時，它會在記憶體中修改遊戲的文字繪製方式，讓遊戲能顯示中文和正確換行。`Geneforge Mutagen.exe` 本身完全沒有被修改。原本的 SDL2.dll 改名為 `SDL2_real.dll` 一併附上，所有 SDL 功能都轉交給它處理。

這種「替換 DLL、在記憶體中修改程式」的做法，有時會被防毒軟體當成可疑行為而**誤報**。本中文化：

- 不連網、不讀取遊戲資料夾以外的檔案，只寫入遊戲資料夾裡的 `zh_poc_log.txt`
- 原始碼完整公開在 [`source/`](source/) 資料夾
- [VirusTotal 掃描結果](https://www.virustotal.com/gui/file/de082dbacce7e93c0b8cf006a416955b88dd6ae66d818c9272c0f4bb664ee1d3)：68 家防毒軟體中 1 家報毒（Cynet，機器學習引擎的誤報），Microsoft Defender、卡巴斯基、ESET、Avast、諾頓等皆未偵測
- 附有下方的 SHA-256 雜湊值，可確認檔案沒被修改過

如果防毒軟體擋下或刪除了 `SDL2.dll`，可以把遊戲資料夾加入例外。以 Windows 安全性為例：

1. 開啟「Windows 安全性」→「病毒與威脅防護」→「管理設定」
2. 往下找到「排除項目」→「新增或移除排除項目」
3. 「新增排除項目」→「資料夾」→ 選擇遊戲資料夾

請不要為此整個關閉防毒軟體。如果對檔案有疑慮，請不要使用本中文化。

## 常見問題

**遊戲更新後中文不見了？**
重新貼上一次即可。如果更新後遊戲無法正常運作，請先用上面的方法移除，等待中文化更新。

**存檔會受影響嗎？**
不會。英文版的存檔可以直接讀取。

**跟其他模組相容嗎？**
同樣會替換 `SDL2.dll` 的工具或模組無法和本中文化同時使用。

## 錯誤回報

請到本頁上方的 **Issues** 回報（或到發布文章底下留言），並附上：

1. 遊戲資料夾裡的 `zh_poc_log.txt`
2. 截圖，以及發生的地點或情況

## 檔案雜湊值（SHA-256，v1.0）

```
de082dbacce7e93c0b8cf006a416955b88dd6ae66d818c9272c0f4bb664ee1d3  SDL2.dll
aae1e2c1a5a2a360be4d849a503ced184425913f89b5f5967ac7231281970d0b  SDL2_real.dll
6e6755fdd25c98b5a03d271d8a09aec98c2937ff32e9079bc499c80fa7f88209  zh_exe_text.txt
bc6f6b5e2a0349f427b27e99af8a4b89b2db5d9540c07ad67c4961d48c58534c  Geneforge Mutagen Files\GF1ScenData.dat
```

## 製作人員

- 企劃、校對、實機測試：ilove305mmm
- 翻譯與程式：Claude Opus 5.5（Anthropic）

## 更新紀錄

- **v1.0**（2026-11-28）：首次發布

## 聲明與授權

- 本中文化為非官方愛好者作品，與 Spiderweb Software 無關。遊戲版權屬 Spiderweb Software 所有，請到 [Steam](https://store.steampowered.com/app/1424710) 支持正版。
- 本中文化**免費**散布，**禁止任何形式的販售或收費**。
- 歡迎轉載介紹，但請附上本頁連結；請勿修改檔案後再散布。
- 若官方推出中文版，本中文化將停止更新。
- `SDL2_real.dll` 為 [SDL](https://www.libsdl.org/) 函式庫，依 zlib 授權散布。
