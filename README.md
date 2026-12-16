# NEON RUNNER - Cyber Parkour

C++ + Raylib 编写的科幻霓虹风跑酷游戏，编译为 WebAssembly 运行在浏览器中。

## 玩法
- `空格 / ↑ / W` — 跳跃 / 二段跳
- `↓ / S` — 滑铲（躲低空飞弹）
- 躲开尖刺、导弹和高台，收集金币，速度会越来越快！

## 在线游玩
开启 GitHub Pages 后访问: https://lichao-bigbigli.github.io/cgame/

## 本地构建网页版
```bash
em++ runner.cpp -o web/index.html \
  -I~/raylib/src -L~/raylib/src -lraylib.web \
  -s USE_GLFW=3 -DPLATFORM_WEB -s ALLOW_MEMORY_GROWTH=1 \
  --shell-file ~/raylib/src/minshell.html
```

## 本地构建桌面版 (macOS)
```bash
clang++ -std=c++17 runner.cpp -o runner -I/opt/homebrew/include -L/opt/homebrew/lib -lraylib \
  -framework OpenGL -framework Cocoa -framework IOKit -framework CoreAudio -framework CoreVideo
```
