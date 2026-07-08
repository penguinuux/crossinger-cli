# Crossinger - Crosshair CLI Overlay

Uma aplicação CLI minimalista escrita em C para Linux que exibe um cursor (crosshair) overlay customizável e transparente que sobrepõe todas as janelas do sistema (ótimo para jogos que não possuem mira nativa ou para testes de centralização).

## Recursos

- **Sobreposição total (Overlay)**: Exibe a mira acima de qualquer aplicação ou jogo (tanto em modo janela quanto tela cheia sem bordas).
- **Entrada Click-Through**: Cliques do mouse passam direto pela janela da mira para que não haja interferência no seu jogo ou workflow.
- **4 Tipos de Cursores Comuns**:
  1. Cruz Clássica (Classic Cross)
  2. Ponto de Precisão (Dot)
  3. Círculo Reticular (Circle)
  4. Retículo em T (T-Shape)
- **Interface CLI Dinâmica**: Atualiza o terminal em tempo real conforme você interage com o teclado (usando leitura em modo raw assíncrona).
- **Ajustes Avançados via Teclado**:
  - Ajuste fino da posição pixel por pixel usando as **setas do teclado**.
  - Rotação de cores (Verde, Vermelho, Azul, Amarelo, Ciano, Magenta, Branco, Preto).
  - Controle de tamanho, gap central (abertura da cruz), espessura das linhas e ativação/desativação do ponto central.

## Dependências

Você precisará do compilador GCC e das bibliotecas de desenvolvimento do X11 (`libX11`, `libXext` e `libXfixes`). Em distribuições baseadas no Ubuntu/Debian, você pode instalá-las com:

```bash
sudo apt update
sudo apt install build-essential libx11-dev libxext-dev libxfixes-dev
```

## Como Compilar

Para compilar o projeto, basta rodar o comando `make` no diretório raiz:

```bash
make
```

Isso gerará o executável compilado `crossinger`.

## Como Executar

Execute o binário pelo terminal:

```bash
./crossinger
```

> [!NOTE]
> A aplicação precisa ser executada sob um servidor gráfico X11 (ou XWayland, que é o padrão da maioria das distribuições modernas). Certifique-se de que a variável de ambiente `DISPLAY` está corretamente configurada (ex: `export DISPLAY=:0`).

## Atalhos e Controles

Quando o programa estiver rodando no terminal, você poderá controlar a mira instantaneamente pressionando as seguintes teclas:

| Tecla | Ação |
| :--- | :--- |
| `1` | Alterna para o tipo de cursor **Cruz Clássica** |
| `2` | Alterna para o tipo de cursor **Ponto de Precisão (Dot)** |
| `3` | Alterna para o tipo de cursor **Círculo Reticular** |
| `4` | Alterna para o tipo de cursor **Retículo em T (T-Shape)** |
| `c` ou `C` | Cicla entre as cores disponíveis |
| `+` ou `=` | Aumenta o tamanho do cursor |
| `-` | Diminui o tamanho do cursor |
| `G` | Aumenta o gap central (abertura das linhas da cruz) |
| `g` | Diminui o gap central |
| `T` | Aumenta a espessura da linha |
| `t` | Diminui a espessura da linha |
| `d` ou `D` | Ativa/Desativa o ponto central nos tipos 1, 3 e 4 |
| `Setas` | Ajuste fino da posição na tela (move a mira 1 pixel por vez) |
| `r` ou `R` | Reseta a posição da mira de volta para o centro exato da tela |
| `q` ou `Q` | Fecha a janela do overlay e encerra a aplicação com segurança |
