# Arquitetura

## Visão geral

A aplicação é dividida em quatro blocos principais:

1. Entrada de dados
- Seleção de pasta de cor e pastas de máscara via diálogo nativo Windows.
- Descoberta e ordenação dos PNGs por nome de arquivo.

2. Pré-processamento em CPU
- Leitura de PNG com `stb_image`.
- Conversão de máscara RGB para escala de cinza por luminância.
- Downsample opcional (por divisor selecionado na UI).
- Preenchimento de fatias de máscara faltantes com zeros.

3. Upload para GPU
- Pilha de cor em `GL_TEXTURE_2D_ARRAY` (`GL_RGBA8`).
- Pilha de máscara em `GL_TEXTURE_2D_ARRAY` (`GL_R8`).

4. Renderização e interface
- Instanced draw de um quad por fatia (`glDrawArraysInstanced`).
- Vertex shader posiciona cada plano em Z conforme `voxelZ`.
- Fragment shader aplica máscara e alpha dithering (Bayer 4x4).
- UI em ImGui para controle de pilhas, voxel e resolução.

## Pipeline de render

1. `DrawScene` calcula dimensões físicas do bloco:
- `worldW = width * voxelX * divisorResolucao`
- `worldH = height * voxelY * divisorResolucao`
- `spacingZ = voxelZ`

2. Shader de vértice:
- Cria posição 3D do plano atual usando `gl_InstanceID`.
- Empilha ao longo do eixo Z (vertical).

3. Shader de fragmento:
- Busca cor da fatia atual.
- Busca alpha da máscara ativa (se houver).
- Converte alpha contínuo em cobertura binária via matriz Bayer 4x4 (`discard`).

## Estratégia de performance

- Texturas em array evitam trocas frequentes de textura por fatia.
- Dithering ordered (4x4) é barato computacionalmente.
- Downsample em CPU reduz memória e custo de amostragem na GPU.
- Render sem iluminação dinâmica.

## Câmera

- Orbital em torno do centro do volume.
- `lookAt` com `up = Z`.
- Scroll para zoom e botão direito para rotação.
