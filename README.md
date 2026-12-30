# 彈珠檯

同一張彈珠檯的兩個版本。GBA 版配合小螢幕重新畫過，物理照著網頁版移植。

| 版本 | 檔案 | 怎麼玩 |
| --- | --- | --- |
| 網頁版 | [`index.html`](index.html) | 下載後用瀏覽器打開，單一檔案，不需要網路 |
| GBA 版 | [`gba/pinball.gba`](gba/pinball.gba) | 用 GBA 模擬器或掌機開啟 |

## 操作

| | 網頁版 | GBA 版 |
| --- | --- | --- |
| 左擋板 | `Z`、`←`，或觸控左半邊 | 十字鍵 `←` `↓`、`L` |
| 右擋板 | `/`、`→`，或觸控右半邊 | `A`、`B`、`R` |
| 發球 | 按住任一擋板鍵蓄力，放開發射 | 同左 |
| 選單 | 無，用上方的開關換回電腦玩 | `START` |

- 一局三球。沒人玩的時候，電腦會自己玩。
- 網頁版的最高分存在瀏覽器裡。
- GBA 版有前十名排行榜，可以輸入三個字母的名字，存在卡帶存檔（SRAM）裡。

## 編譯 GBA 版

Windows 上需要 Python（含 Pillow）和 Arm GNU Toolchain：

```
winget install Arm.ArmGnuToolchain
pip install pillow
gba\build.bat
```

`gba/test/` 是在電腦上跑的測試，其中 `compare.mjs` 和 `lockstep.mjs` 用來比對 GBA 版和網頁版的物理。
