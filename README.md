# SniperEliteLocalCoopMod — Sniper Elite (2005, PC Steam): coop local y mando

> [!IMPORTANT]
> **Sin Ultimate ASI Loader el mod no hace nada.** Descarga la versión de 32 bits (x86) [aquí](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases) y copia su `dinput8.dll` junto a `SniperElite.exe`.
>
> **The mod does nothing without Ultimate ASI Loader.** Get the 32-bit (x86) version [here](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases) and copy its `dinput8.dll` next to `SniperElite.exe`.

Mod personal que reactiva el **coop en pantalla dividida** de las versiones de consola en la versión de PC, y añade **soporte de mando XInput** con la distribución de PS2.

No contiene ni distribuye archivos del juego: todo es código propio. Lo que hace falta de los datos del juego (las miras de pantalla dividida) se **genera en el PC del usuario** a partir de su propia copia.

## Requisitos

- Sniper Elite de Steam (`SniperElite.exe` original; los plugins comprueban los bytes antes de tocar nada).
- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) como `dinput8.dll` en la carpeta del juego.

## Plugins (carpeta `scripts\`)

| Plugin | Qué hace | Configuración |
|---|---|---|
| `SniperElite.XInputPad.asi` | Mando XInput con distribución de PS2: iconos de botones en los avisos, vibración, menús con el mando y ruleta de objetos como en consola. En coop pasa a ser el jugador 2. También se publica suelto en [SniperEliteXInputPad](https://github.com/Mohammed47107/SniperEliteXInputPad). | `SniperElite.XInputPad.ini` — ver [XInputPad/MAPEO.md](XInputPad/MAPEO.md) |
| `SniperElite.Coop.asi` | Coop local en pantalla dividida: activa el modo coop, controles separados por jugador y miras de pantalla dividida. | `SniperElite.Coop.ini` (se crea al primer arranque) |

## Cómo jugar en coop

1. `Activado=1` en `SniperElite.Coop.ini` (o pulsa **F9** en el menú para alternar; suena un aviso).
2. **Single Player Game** → empieza o carga cualquier misión.
3. Jugador 1: teclado y ratón (sus controles normales). Jugador 2: mando.

Reanimar, objetivos, guardar, cargar, reiniciar misión y pasar a la siguiente misión funcionan como en consola.

Mando del jugador 2 (distribución de PS2): la cruceta ←/→ abre y recorre la ruleta de objetos, ↑/↓ cambia de arma (en la mira: ↑/↓ zoom, ←/→ inclinarse). Las granadas se lanzan con R1 y Triángulo. Cada botón se puede cambiar en `[Jugador2]` de `SniperElite.Coop.ini`.

¿Tienes dos monitores? Con [SniperEliteLocalCoop2Screens](https://github.com/Mohammed47107/SniperEliteLocalCoop2Screens) cada jugador usa el suyo a pantalla completa.

## Autoapuntado de consola

La versión de PC trae el sistema de autoapuntado de consola, pero apagado. El plugin lo reactiva **para ambos jugadores**: el jugador 1 con teclado y ratón (tecla **Lock Target**, por defecto **Q**) y el jugador 2 con el mando (**LB / L1**). Se configura en `[Autoapuntado]`:

| `Modo` | Comportamiento |
|---|---|
| `0` | Como en PC: sin autoapuntado. |
| `1` | Solo al mantener Lock Target (Q / LB) se fija el objetivo. |
| `2` (por defecto) | Como en PS2: autoapuntado "idle" siempre activo y Lock Target fija el objetivo. |

Problema conocido: el indicador visual del seguimiento del objetivo puede verse mal, pero el fijado funciona correctamente en la práctica.

## Cómo funciona (resumen técnico)

- El modo de partida está en `0x7e33b0` (1 = un jugador, 2 = coop en pantalla dividida). Al cargar `environments\level*` el plugin lo pone en 2; al volver al menú lo restaura.
- Cada jugador local pide sus controles a `0x628940(N)`, que en PC siempre devolvía el mismo bloque. El plugin devuelve para el jugador 2 un bloque propio que apunta al joystick nativo del motor (botones `0x1c1+n`, ejes 3/4 y 24/25), que XInputPad alimenta con el mando.
- Autoapuntado: `0x570aa0` aplica la orden de cada jugador (flags en orden+0x0c). El bit `0x4000` pone el autoapuntado en modo 1 y `0x08` fija el objetivo, pero en PC el bit `0x2000` (que lo vuelve a modo 0) llega siempre y Lock Target nunca genera `0x08`. El plugin identifica a qué jugador pertenece cada orden, añade `0x4000`/`0x08` y quita `0x2000`.
- Las miras de pantalla dividida (`mausermp`, `naganmp`, `springmp`) no existen en PC: se generan desde `*pc.dds` (DXT5) con zoom vertical y compresión horizontal, en `scripts\CoopCache\`.

## Compilar

MinGW de 32 bits (`C:\MinGW`):

```
gcc -O2 -shared -s -o SniperElite.Coop.asi Coop\coop.c -static-libgcc
gcc -O2 -shared -s -o SniperElite.XInputPad.asi XInputPad\xinputpad.c -static-libgcc -lgdi32 -luser32
```

`CoopSpy/` es la herramienta de investigación usada para descubrir todo esto (no forma parte del mod).

## Instalación rápida

1. Instala Ultimate ASI Loader (`dinput8.dll`) en la carpeta del juego, si no lo tienes.
2. Descarga el `.zip` de [Releases](../../releases) y descomprímelo en la carpeta del juego (donde está `SniperElite.exe`).
3. Abre el juego una vez: se crearán `SniperElite.Coop.ini` y `SniperElite.XInputPad.ini` para configurarlos.

## Aviso

Mod no oficial, sin relación con Rebellion. Necesitas tu propia copia de Sniper Elite (Steam). Este repositorio no contiene ningún archivo del juego.

## Hecho por amor al juego

Este proyecto es **gratuito y sin ánimo de lucro**. Está hecho por aficionados, por puro amor a Sniper Elite: no se vende ni se gana dinero con él.

**Si tienes derechos sobre el juego** y crees que algo de este repositorio cruza un límite, avísanos abriendo un [issue](../../issues), por favor. Lo revisaremos y retiraremos lo que haga falta lo antes posible, sin necesidad de llegar a una reclamación formal (DMCA).

*This is a **free, non-profit** fan project, made purely out of love for Sniper Elite. It is not sold and makes no money. **If you hold rights to the game** and believe anything here crosses a line, please let us know by opening an [issue](../../issues). We will review it and remove whatever is needed as soon as possible, with no need for a formal DMCA claim.*

## Créditos

- **Mohammed47107**: idea del proyecto, pruebas, investigación del juego y dirección del mod.
- **Claude (Anthropic)**: asistente de IA; código de los plugins e ingeniería inversa del ejecutable, hecho junto al autor.

## Pendiente

- Coop **online** (cada jugador en su PC), objetivo final del proyecto.
- Movimiento analógico real para el jugador 1 con mando (estilo GInput).

## Licencia

MIT (ver [LICENSE](LICENSE)).
