# Comi 动作帧扩展

把真正的舞蹈/游泳帧放到本目录即可自动启用，无需改代码：

```text
dance_0.png
dance_1.png
...
swim_0.png
swim_1.png
...
```

要求：

- PNG，透明背景；
- 建议 200×200 或同比例；
- 文件名从 `_0` 开始连续编号；
- 全部帧同一角色、同一画布对齐；
- 帧数不限，按每秒约 10 帧播放。

加载规则：

1. 优先使用 `dance_*.png` / `swim_*.png`；
2. 没有时回退到现有 Comi 组合帧：
   - dance：wave + jump + look
   - swim：stretch + waiting + 水波

新增帧请同步更新 `ATTRIBUTION.md`，并确认许可证允许分发。
