# R2D2Frets

Jeu de rythme 3D en C++23 / OpenGL 3.1 propulsé par **R2D2Engine2D**, avec génération automatique de partitions par spectrogramme Mel et inférence IA (ONNX Runtime sur PC & NPU Hailo-10H sur Raspberry Pi 5).

## Compilation

### PC (Linux / Windows avec ONNX Runtime)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_ONNX=ON
cmake --build build --parallel
./build/R2D2Frets "chemin/vers/musique.mp3"
```

### Raspberry Pi 5 + AI HAT+ 2 (Hailo-10H)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_HAILO=ON
cmake --build build --parallel
./build/R2D2Frets "chemin/vers/musique.mp3"
```
