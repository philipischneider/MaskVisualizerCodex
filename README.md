# MaskVisualizerCodex

Visualizador 3D interativo de pilhas de PNG para dados anatômicos (como Visible Human), usando empilhamento de planos texturizados em OpenGL.

## Objetivo

O aplicativo carrega:
- Uma pilha de imagens de cor (PNG).
- Uma ou mais pilhas de máscara (PNG), selecionáveis em tempo real.

A visualização é feita por **planos 2D empilhados no eixo Z (vertical)**, sem raycasting/volume rendering tradicional.

## Principais recursos

- Carregamento por pasta (ordem alfabética/numérica dos PNGs).
- Câmera interativa (zoom e rotação).
- Múltiplas pilhas de máscara, com troca em tempo real.
- Máscaras RGB convertidas por luminância.
- Máscaras ausentes inferidas como transparência total (zeros).
- Alpha dithering (ordered Bayer 4x4 / screen-door) para performance e evitar problemas do alpha blending convencional.
- Escala física por voxel configurável na UI (padrão: 0.33 x 0.33 x 1.0 mm).
- Redução de resolução em memória (sem alterar arquivos originais), aplicada em pilhas de cor e máscara.

## Stack técnica

- C++20
- OpenGL 3.3 Core
- GLFW
- GLAD
- Dear ImGui
- stb_image
- glm
- CMake

## Estrutura do projeto

- `src/main.cpp`: núcleo da aplicação (UI, carregamento, render, câmera).
- `src/FolderPickerWin.cpp`: seletor de pasta nativo no Windows.
- `include/FolderPickerWin.h`: interface do seletor.
- `shaders/volume_planes.vert`: posicionamento dos planos empilhados.
- `shaders/volume_planes.frag`: amostragem cor/máscara + alpha dithering.
- `docs/ARCHITECTURE.md`: arquitetura e fluxo interno.
- `docs/DATA_AND_MASK_RULES.md`: regras de mapeamento de arquivos e máscaras faltantes.

## Dependências com vcpkg (Windows)

Com `vcpkg` instalado em `C:\vcpkg`:

```powershell
C:\vcpkg\vcpkg.exe install glfw3 glad imgui[glfw-binding,opengl3-binding] glm stb --triplet x64-windows
```

## Build

```powershell
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Release
```

Executável:

- `build/Release/MaskVisualizer.exe`

## Uso rápido

1. `Selecionar Pilha de Cor` e escolher pasta dos PNGs base.
2. `Adicionar Pilha de Mascara` para cada conjunto de máscara.
3. Escolher `Mascara ativa`.
4. Ajustar voxel (X/Y/Z mm) e redução de resolução.
5. Navegação 3D:
- Botão direito: rotacionar
- Scroll: zoom

## Controles e comportamento

- Eixos: X e Y no plano da imagem; **Z é vertical e também eixo de empilhamento**.
- `Reducao de resolucao`: reduz as imagens carregadas em memória (cor e máscara) para ganho de performance.
- `Opacidade da mascara`: escala global da contribuição da máscara.

## Observações de dados (Visible Human)

- Imagens base RGBA: apenas RGB é considerado (alpha original ignorado).
- Máscaras em RGB: convertidas para luminância.
- Máscara preta absoluta (0): totalmente transparente.
- Máscara branca (255): opaca.

## Limitações atuais

- Sem iluminação/sombreamento avançado (intencional).
- Renderização por planos, não por raymarching volumétrico.

## Licença

MIT. Veja [LICENSE](LICENSE).
