# backrooms-opengl

图形学上机作业：第一人称"后室"漫游。C++ + OpenGL 3.3，没用了引擎，也没用模型加载库。
每次启动随机生成一片走廊网络：黄墙纸、潮地毯、嗡嗡响的荧光灯、坡道和分支，尽头有一把面壁的椅子。
几何、纹理、声音全部运行时生成，仓库里没有任何图片/音频资源文件。

![出生走廊](screenshots/tour_20261128_start_corridor.png)

## 跑起来

我这台是 Windows + MSYS2 ucrt64 的 g++ 15.2，CMake 和 Ninja 用的 VS2026 自带的那份。GLFW 源码在 `third_party/` 里，CMake 会自己把它编成静态库：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cd build
./backrooms.exe
```

VS 路线见 `项目说明.md` 第二节，那节还记了我踩的坑（exe 从 PATH 里加载到 Git 自带的旧 libstdc++ 随机段错误，查了一晚上）。

## 操作

| 按键 | 作用 |
| --- | --- |
| WASD / Shift | 走路 / 快走 |
| 鼠标 | 转视角 |
| F | 雾开关，用来对比雾的效果 |
| M | 静音 |
| F12 | 截图（BMP，存 screenshots/） |
| ESC | 退出 |

命令行：`--seed N` 复现某个布局，`--tour` 自动截 6 个预设机位后退出（说明文档里的图就是这么来的）。

## 再看几张

seed = 20261128：

![面壁椅子](screenshots/tour_20261128_chair_room.png)
尽头开间里那把面壁的椅子，全场景唯一的叙事钩子。

![闪烁灯](screenshots/tour_20261128_flicker_light.png)
老化灯管变暗的瞬间，灯板和嗡声一起灰下去。

![雾](screenshots/tour_20261128_fog_corridor.png)
指数雾把远处吞进黄霾里，按 F 可以开关对比。

## 仓库里有什么

- `src/Level.h` —— 随机布局、坡道、碰撞（椅子和立柱的 AABB 也参与）
- `src/ProcTex.h` —— 5 张程序化纹理（整数哈希 + 值噪声 fbm）
- `src/Audio.h` —— 合成音频：灯管嗡声、地毯脚步，waveOut 流式输出
- `src/main.cpp` —— 渲染循环、FBO 后期（暗角/颗粒/色偏）、右上角小地图
- `shaders/` —— 6 个独立着色器文件，运行时从磁盘读
- `项目说明.md` —— **作业文档看这个**：设计意图、7 张截图、约束自查都在里面

声音压得很低，戴耳机听比较完整。