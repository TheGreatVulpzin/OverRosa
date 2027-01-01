[Read the README in English here! / Leia o README em inglês aqui!](README.md)

<!-- Logo: docs/images/logo.png -->

# OverRosa

[![CI](https://github.com/TheGreatVulpzin/OverRosa/actions/workflows/ci.yml/badge.svg)](https://github.com/TheGreatVulpzin/OverRosa/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/TheGreatVulpzin/OverRosa)](https://github.com/TheGreatVulpzin/OverRosa/releases)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
![Language: C](https://img.shields.io/badge/language-C-A8B9CC?logo=c&logoColor=white)
![Platform: Windows x86](https://img.shields.io/badge/platform-Windows%20x86-lightgrey)
![Last commit](https://img.shields.io/github/last-commit/TheGreatVulpzin/OverRosa)

### Um client de Sub Rosa com suporte a mods!!

Aopa! O OverRosa é um client customizado para o Sub Rosa 0.24, baseado no [OpenSubRosa](https://github.com/TheGreatVulpzin/OpenSubRosa24).

Agora com suporte a mods, sejam instalados no seu client ou enviados pelo servidor, que adicionam conteúdo próprio, como mapas, modelos, texturas, sons e mais!!

Por enquanto só temos o esqueleto, mas estamos trabalhando para ter uma base forte e legal para mods e mais, que se conecta direto com o sistema do SubVulpes!

![A tela de entrada, com os mods e plugins do servidor](docs/images/join-mods.png)

## O Que Tem Nele?

- **Entrada em servidores melhorada:** Antes de entrar, você vê algumas coisas sobre o servidor, como os mods e mais informações!!
- **Suporte básico a mods:** Bom, dá para ter algum tipo de mod por enquanto!
- **Sincronização com o servidor:** Agora o servidor pode sincronizar os mapas com o seu client!!!

![O Mod Manager](docs/images/mod-manager.png)

### Em Breve

Algumas coisas legais que já estão no código, mas ainda não saíram em uma release:

- Armas, itens e carros novos feitos por mods.
- Suporte a modelos customizados, para itens e entidades!
- Efeitos, textos, sons e mais!!
- Umas otimizações legais do OSR.

E em breve, suporte a Lua para mods mais elaborados!

![Três armas feitas por mods](docs/images/demo-guns.gif)

## Início Rápido

### Só Quer Jogar?

1. Baixe o client mais recente (`OverRosa-client-<version>.zip`) em [Releases](https://github.com/TheGreatVulpzin/OverRosa/releases).
2. Extraia o zip em uma pasta nova.
3. Abra `opensubrosa_client.exe`.
4. Clique em **Join** e escolha um servidor. Se ele tiver mods, escolha o que você quer e clique em **Join** de novo.

Você não precisa do jogo original, o zip já vem com tudo.

## Desenvolvimento

- [Como Compilar](CONTRIBUTING.md#build-and-test)
- [Como Empacotar um Mod](docs/pack.md)
- [Como Converter um Modelo](docs/model-convert.md)
- [Mod de Exemplo](examples/demo-guns/README.md)
- [Documentação Estendida](docs/README.md)
- [Como Contribuir](CONTRIBUTING.md)

## Projetos Relacionados

| Projeto | Descrição |
| --- | --- |
| [OpenSubRosa](https://github.com/TheGreatVulpzin/OpenSubRosa24) | O jogo e o servidor recompilados em que o OverRosa se baseia. |
| [SubVulpes](https://github.com/TheGreatVulpzin/SubVulpes) | Base de servidor com plugins e ferramentas de admin. |
| [SubVulpes Workshop](https://github.com/TheGreatVulpzin/SubVulpes-Workshop) | O repositório onde ficam os plugins e mods do SubVulpes! |

## Licença

O OverRosa está licenciado sob a GNU General Public License v3.0. Veja [LICENSE](LICENSE) para detalhes.

As bibliotecas e as outras coisas que usamos estão nos [Créditos](CREDITS.md).

## Aviso

O Sub Rosa foi criado pela Cryptic Sea. O OverRosa e os projetos relacionados são não oficiais e feitos por fãs, com código descompilado do jogo original. A Cryptic Sea não endossa nem tem nada a ver com eles.

Porém, os downloads incluem arquivos originais do jogo. Eles pertencem à Cryptic Sea, e nossa licença não cobre esses arquivos.

## Aviso de IA

Este repositório foi criado com a ajuda do OpenAI Codex, Claude Code e DeepSeek Harness para o código e a instrumentação. Maaaaasss, eu tive que orientar bastante a caçamba da IA para fazer o que eu queria da forma que queria...
