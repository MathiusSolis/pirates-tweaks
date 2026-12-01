# PiratesTweaks

> **Hecho con IA.** La ingeniería inversa, el parche y esta documentación los hizo un asistente de IA (Claude, de
> Anthropic), trabajando en vivo sobre el juego con el autor, que probó cada paso en el juego y decidió cómo debía
> verse el resultado. El autor es programador, pero no especialista en bajo nivel/x86 ni en modding de juegos. Todo
> lo necesario para comprobar, recompilar o mejorar el trabajo está en este repositorio, para que alguien con esa
> experiencia pueda verificarlo o llevarlo más allá. Ver [docs/RESEARCH.md](docs/RESEARCH.md) (en inglés).

[English](README.md) · **Español**

Correcciones para **LEGO Pirates of the Caribbean: The Video Game** (PC, versión de Steam, `LEGOPirates.exe`
1.1.0.0): pantallas panorámicas desde 16:9 hasta 32:9 y tirones por encima de 60 fps.

## Qué corrige

Probado por el autor a 3840x1080 (32:9), 2560x1080 (21:9) y 1920x1080 (16:9).

| Problema | Con PiratesTweaks |
|---|---|
| El HUD (retratos, corazones, contadores, textos) es demasiado grande y se corta por arriba en pantallas panorámicas; el número del contador queda debajo de su moneda | Mismo tamaño que en 16:9, con los grupos de jugador desplazados hacia los lados de la pantalla |
| Las piezas recogidas saltan antes de volar al contador | Vuelan desde donde estaban hasta la moneda |
| Contador de piezas del muelle (hub): monedas encima de los dígitos | Moneda, dígitos, moneda |
| Panel de capítulos del muelle y pantalla de pausa: la botella y la brújula quedan al lado de sus contadores | Encima de sus contadores |
| Barra de piezas al 100 % cortada por arriba | Visible y centrada |
| Selección de personaje (muelle, juego libre) y rueda de personajes del modo historia: iconos demasiado grandes y superpuestos, animaciones con saltos | Distribuidos como en 16:9, con animaciones fluidas |
| Los retratos flotantes (personaje por comprar, la zanahoria del burro) siguen al jugador en lugar de quedarse sobre su objeto | Fijos sobre su objeto |
| Autoapuntado: el cursor y el objetivo desfasados | El objetivo se fija como en el juego original |
| **Tirones** por encima de 60 fps al caminar entre zonas (muelle, algunos niveles, transiciones de carga): el juego se limitaba a sí mismo a 60 fps durante cada precarga de zona | Fluido a cualquier tasa de fotogramas |

Opcional: multiplicador del **campo de visión de la cámara** (ver Configuración). En pantallas panorámicas el juego
estrecha la vista vertical; un valor como 1.2 muestra más del nivel. El HUD y los efectos lo siguen.

No compatible: pantallas más anchas que 32:9 (los niveles no están modelados tan lejos hacia los lados). Lo más
estrecho que 16:9 se deja tal como lo dibuja el juego.

## Instalación

Requisitos:
- La versión de **Steam**, `LEGOPirates.exe` 1.1.0.0. Las demás versiones se detectan y se dejan sin tocar (ver el
  registro).
- Un cargador de ASI: [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), compilación Win32,
  renombrado a **`dinput8.dll`** (el juego carga DirectInput 8).
- En las opciones del juego, la relación de aspecto debe ser la automática (según la pantalla), que es la
  predeterminada.

Pasos:
1. Copia `dinput8.dll`, `PiratesTweaks.asi` y `PiratesTweaks.ini` a la carpeta del juego, junto a
   `LEGOPirates.exe`.
2. **Linux / Steam Deck (Proton):** Wine solo usa un `dinput8.dll` nativo cuando se le pide. Opciones de lanzamiento
   de Steam:
   ```
   WINEDLLOVERRIDES="dinput8=n,b" %command%
   ```
   Si tu resolución no aparece en la lista del juego (Proton ofrece su propia lista de modos a pantalla completa),
   GE-Proton puede añadirla, por ejemplo:
   ```
   WINE_FULLSCREEN_FSR=1 WINE_FULLSCREEN_FSR_CUSTOM_MODE=3840x1080 WINEDLLOVERRIDES="dinput8=n,b" %command%
   ```
3. Inicia el juego. `PiratesTweaks.log` aparece junto al `.asi`, por ejemplo:
   ```
   PiratesTweaks 1.0
   Installed: wide-screen HUD, menus and effects (16:9..32:9), stutter fix (frame limiter)
   Screen ratio 3.5556: wide-screen fixes on
   ```

La forma de la pantalla se lee del juego constantemente: cambiar la resolución dentro del juego no requiere reiniciar.
Para desinstalar, borra `PiratesTweaks.asi`.

## Configuración (`PiratesTweaks.ini`)

```ini
[PiratesTweaks]
FOV = 1.0
```

| Clave | Significado |
|---|---|
| `FOV` | Multiplicador del campo de visión de la cámara, de 0.5 a 2.0. `1.0` = la cámara del juego. Los valores más altos alejan la vista. El valor adecuado depende del gusto y de la altura física de la pantalla: 1.2 va bien en una pantalla 32:9 de 1080 píxeles de alto; una pantalla más alta con la misma forma puede no necesitar ninguno. |

## Compilar desde el código fuente

En Arch / CachyOS:

```sh
sudo pacman -S mingw-w64-gcc python
make          # builds PiratesTweaks.asi
make dist     # dist/PiratesTweaks-1.0.zip: PiratesTweaks.asi, PiratesTweaks.ini, README.md, LICENSE
```

En otros sistemas sirve cualquier toolchain MinGW-w64 i686. Todo el mod es `src/piratestweaks.c`.

## Cómo funciona (versión corta)

- El juego dibuja su HUD, sus menús y los efectos en pantalla como pequeños objetos 3D a través de la **cámara del
  mundo**. En pantallas panorámicas el juego estrecha el campo de visión de esa cámara (16:9 0.656, 21:9 0.586, 32:9
  0.516 rad), de modo que todos ellos crecían, se salían de la pantalla o se alejaban de aquello a lo que pertenecen.
  El mod los devuelve a su aspecto de 16:9 con factores calculados a partir de la cámara en vivo:
  Ky = tan(fov/2) / tan(0.65625/2) para tamaños y alturas, Kx = Ky × ratio/(16/9) donde el juego ya comprime los
  anchos, y los textos en espacio de pantalla por (16/9)/ratio.
- Cada función de dibujo se intercepta en su entrada y solo corrige a los llamadores que lo necesitan (seleccionados
  por dirección de retorno); todo lo demás se deja como lo dibuja el juego.
- Tirones: mientras se precarga la siguiente zona, el limitador de fotogramas cambiaba su objetivo a 60 fps. Un solo
  byte lo elimina.
- Las correcciones se probaron primero en vivo sobre el juego en ejecución; el mod escribe el mismo código
  (`src/caves.h`, generado por `tools/research/dump_caves.py`) en el extremo vacío de la sección de código del
  ejecutable, y un hilo actualiza los factores de corrección. El código se descifra al inicio (SteamStub): el mod
  espera a que aparezcan los bytes originales antes de parchear y no parchea nada si nunca coinciden.

Los detalles están en [docs/RESEARCH.md](docs/RESEARCH.md) (en inglés).

## Relacionado

El mismo tipo de correcciones para otros juegos LEGO: StudGrab y StutterFix (LEGO Star Wars: The Complete Saga),
TrilogyTweaks (LEGO Star Wars II), Lego Star Wars (2005) Fix – Widescreen Extra Fix.

## Créditos

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) de ThirteenAG.
- Herramientas: Ghidra, capstone, gdb, perf, GNU binutils / MinGW-w64.

## Licencia

GPL-3.0-only, ver [LICENSE](LICENSE). LEGO, Pirates of the Caribbean y el juego pertenecen a sus respectivos
propietarios. Este repositorio no contiene archivos del juego.
