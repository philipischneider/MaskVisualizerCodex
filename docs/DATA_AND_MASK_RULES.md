# Regras de Dados e Máscaras

## Carregamento da pilha de cor

- O usuário seleciona uma pasta.
- Todos os `.png` são listados e ordenados por nome.
- Cada arquivo vira uma fatia da pilha de cor.

## Carregamento das pilhas de máscara

- É possível registrar múltiplas pastas de máscara.
- A pilha ativa pode ser alternada em tempo real na interface.

## Máscaras RGB e RGBA

- Máscara RGB/RGBA é convertida para 8 bits por luminância:
- `Y = 0.2126*R + 0.7152*G + 0.0722*B`
- Resultado final usado como alpha lógico da fatia.

## Máscaras faltantes

O número de fatias finais sempre segue a pilha de cor.

Se a máscara estiver numerada e houver buracos (ex.: `mask005`, `mask007`):
- A fatia ausente (`mask006`) é tratada como máscara vazia (todos os pixels 0).

Se houver menos arquivos de máscara do que de cor:
- Fatias excedentes recebem máscara vazia.

## Regra de opacidade

- `0` (preto): totalmente transparente.
- `255` (branco): totalmente opaco.

A opacidade final ainda pode ser escalada pela UI (`Opacidade da mascara`).

## Redução de resolução

- Aplicada tanto à pilha de cor quanto às pilhas de máscara.
- Só afeta dados carregados em memória.
- Arquivos originais no disco não são alterados.
