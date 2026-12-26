# pirates-tweaks

> **Hecho con IA.** Todo lo técnico de este repositorio lo hizo Claude, el asistente de IA de Anthropic: la
> ingeniería inversa, el código y la documentación. Trabajamos juntos sobre el juego en vivo: yo probé cada paso y
> decidí cómo tenía que quedar, y el resultado es el que buscaba. No revisé el código en detalle; soy programador,
> pero no especialista en bajo nivel/x86 ni en modding de juegos. Por eso dejé aquí todo lo necesario para comprobar,
> recompilar o mejorar el trabajo, por si alguien con esa experiencia quiere revisarlo o llevarlo más lejos. Ver
> [docs/RESEARCH.md](docs/RESEARCH.md) (en inglés).

[English](README.md) · **Español**

**pirates-tweaks** corrige **LEGO Pirates of the Caribbean: The Video Game** (PC, versión de Steam, `LEGOPirates.exe`
1.1.0.0) en pantallas panorámicas desde 16:9 hasta 32:9, y elimina los tirones por encima de 60 fps.

## Qué corrige

### Pantalla panorámica

Probado por el autor a 3840x1080 (32:9), 2560x1080 (21:9) y 1920x1080 (16:9).

| Problema | Con pirates-tweaks |
|---|---|
| El HUD (retratos, corazones, contadores, textos) es demasiado grande y se corta por arriba en pantallas panorámicas; el número del contador queda debajo de su moneda | Mismo tamaño que en 16:9, con los grupos de jugador desplazados hacia los lados de la pantalla |
| Las piezas recogidas saltan antes de volar al contador | Vuelan desde donde estaban hasta la moneda |
| Contador de piezas del muelle (hub): monedas encima de los dígitos | Moneda, dígitos, moneda |
| Panel de capítulos del muelle y pantalla de pausa: la botella y la brújula quedan al lado de sus contadores | Encima de sus contadores |
| Barra de piezas al 100 % cortada por arriba | Visible y centrada |
| Selección de personaje (muelle, juego libre) y rueda de personajes del modo historia: iconos demasiado grandes y superpuestos, animaciones con saltos | Distribuidos como en 16:9, con animaciones fluidas |
| Niveles de historia, fila de "encuentra estos personajes/objetos" arriba: muy alta, cortada arriba y encimada | Como en 16:9 |
| Muelle, contador sobre la zona de las botellas (minikits): se iba hacia el centro al acercarse el personaje | Fijo sobre las botellas |
| Muelle, contadores de los bloques dorados (por ejemplo "17/24" en la playa): se iban hacia el centro al acercarse el personaje | Fijos sobre los bloques |
| Personaje tapado por el escenario: su mosaico se separaba de la flecha al moverse la cámara y se achicaba con el FOV | Sobre la flecha, como en 16:9, del mismo tamaño con cualquier FOV |
| Final de un nivel, pantalla de resultados: retrato, moneda y contador de los jugadores arriba, cortados y desordenados | En fila, como en 16:9 |
| Brújula de Jack: la rueda para elegir qué buscar quedaba muy al costado del personaje y aplanada | Junto al personaje, redonda, como en 16:9 |
| Los retratos flotantes (personaje por comprar, la zanahoria del burro) siguen al jugador en vez de quedarse sobre su objeto | Fijos sobre su objeto |
| Autoapuntado: el cursor y el objetivo desfasados | El objetivo se fija como en el juego original |

Opcional: multiplicadores del **campo de visión de la cámara** (ver Configuración), uno para jugar, otro para las
cinemáticas y otro para la pantalla de título. En pantallas panorámicas el juego estrecha la vista vertical, y un valor
como 1.2 muestra más del nivel. El HUD y los efectos lo siguen; los menús, los textos y las pantallas de carga mantienen
su tamaño.

No compatible: pantallas más anchas que 32:9 (los niveles no están modelados tan lejos hacia los lados). Las
pantallas más estrechas que 16:9 quedan como las dibuja el juego.

### Tirones (stuttering)

> [!NOTE]
> **Los tirones no tienen que ver con la tasa de FPS en sí**, sino con cómo trabaja el juego por dentro: su limitador
> de FPS baja el objetivo mientras se carga algo. Eso es lo que corrige el mod. En este juego la caída es a 60 FPS,
> así que jugando a 60 no se nota; por encima de eso ocurre a cualquier tasa, sea 75, 200 o 400, y mientras más alta,
> más se nota.
>
> Probado entre 60 y 120 FPS. A tasas mayores debería funcionar igual, siempre que el juego las soporte: no conocemos
> un límite documentado, y si alguna tasa muy alta da problemas, dependerá del juego y no de esta corrección.

#### Tirones al caminar entre zonas

Al caminar entre zonas (el muelle, algunos niveles, las transiciones de carga), el juego carga la siguiente en segundo
plano. Mientras tanto, **su limitador de FPS se quedaba en 60**, así que el juego caía a 60 una y otra vez y volvía a
subir.

Con pirates-tweaks el limitador mantiene su objetivo durante las cargas. La carga sigue igual; solo que el juego ya no
se frena mientras tanto.

## Planeado

Una opción para elegir qué tan cerca de los bordes de la pantalla quedan los grupos del HUD (retratos, corazones,
contadores). En pantallas muy anchas quedan muy separados, y hay quienes los prefieren más al centro.

## Versiones de las tiendas

El objetivo es que funcione con las versiones de **Steam** y de **GOG**. Por ahora solo está probado con la de Steam.
La de GOG suele traer el mismo juego sin la protección de Steam, pero su ejecutable no tiene por qué ser idéntico, así
que está pendiente de comprobar. Si el mod no reconoce el ejecutable, no toca nada y lo indica en el registro.

Para cualquier otra versión, el código está abierto: las direcciones y cómo se encontró cada una están en
[docs/RESEARCH.md](docs/RESEARCH.md) (en inglés), así que se puede adaptar, a mano o con ayuda de una IA.

**Pendiente:** que el mod busque el código que corrige por su forma (su "huella" de bytes) en vez de usar posiciones
fijas del ejecutable, para que funcione con otras compilaciones del juego, como la de GOG, sin tener que adaptarlo.
Ya está hecho en [indy-adventures-tweaks](https://github.com/MathiusSolis/indy-adventures-tweaks).

## Instalación

Descarga `PiratesTweaks-1.0.zip` desde el [último release](https://github.com/MathiusSolis/pirates-tweaks/releases/latest). También puedes compilarlo tú (ver
[Compilar desde el código fuente](#compilar-desde-el-código-fuente)).

Requisitos:
- La versión de **Steam**, `LEGOPirates.exe` 1.1.0.0. Las otras versiones se detectan y no se tocan (ver el
  registro).
- Un cargador de ASI, que no viene en el zip: [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/latest), la versión de 32 bits
  ([descarga directa](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/latest/download/Ultimate-ASI-Loader.zip)). Su `dinput8.dll` va en la carpeta del juego (el juego carga
  DirectInput 8); si el archivo tiene otro nombre, renómbralo a **`dinput8.dll`**.
- En las opciones del juego, la relación de aspecto debe ser la automática (según la pantalla), que es la
  predeterminada, salvo que fijes una con `AspectRatio`.

Pasos:
1. Copia `dinput8.dll`, `PiratesTweaks.asi` y `PiratesTweaks.ini` a la carpeta del juego, junto a
   `LEGOPirates.exe`. En Linux copia también `PiratesTweaks-launch.sh`.
2. **Linux / Steam Deck (Proton):** usa el script como opción de lanzamiento de Steam, con la ruta de la carpeta del
   juego:
   ```
   "/ruta/a/la/carpeta/del/juego/PiratesTweaks-launch.sh" %command%
   ```
   El script hace dos cosas: le dice a Wine que use el `dinput8.dll` de la carpeta (sin eso el mod no se carga) y,
   si en el `.ini` pusiste una `Resolution`, la agrega a la lista de resoluciones de Proton. Proton solo ofrece su
   propia lista a pantalla completa, así que sin el script una resolución como 2560x720 no se puede usar. Si
   prefieres no usar el script, basta con `WINEDLLOVERRIDES="dinput8=n,b" %command%`, pero entonces solo tendrás
   las resoluciones que Proton ya ofrece.
3. Inicia el juego. `PiratesTweaks.log` aparece junto al `.asi`, por ejemplo:
   ```
   PiratesTweaks 1.0
   Resolution: 3840x1080 (game setting), desktop 3840x1080
   Menu: "Pirates Tweaks" row added to the pause menu
   Title menu: "Pirates Tweaks" entry added to the title screen menu
   Camera field of view: gameplay x1.00, cutscenes x1.00, title screen x1.00
   Installed: wide-screen HUD, menus and effects (16:9..32:9), stutter fix (frame limiter)
   Screen ratio 3.5556: wide-screen fixes on
   ```

La forma de la pantalla se lee del juego todo el tiempo, así que cambiar la resolución dentro del juego no requiere
reiniciar. Para desinstalar, borra `PiratesTweaks.asi`.

## Menú dentro del juego

Las opciones del mod están en los **menús del propio juego**: elige **Pirates Tweaks** en el menú de la pantalla de
título (debajo de Opciones) o en el menú de pausa (justo antes de la última fila). Se abre una página del menú del
juego, con su misma letra, sonidos y controles.

| Opción | Qué hace |
|---|---|
| Fix stutter | Activa o desactiva la corrección de tirones. |
| Aspect ratio | `Auto` o una forma fija: 16:9, 21:9 o 32:9. Si en el `.ini` pusiste otra, por ejemplo `2.37`, aparece tal cual. |
| Resolution | `Auto` o una resolución ancha. En `Auto` muestra la que está usando el juego. |
| World FOV | Aleja la cámara mientras juegas, de 1,00 a 1,50. |
| Cutscene FOV | Lo mismo en las cinemáticas, de 1,00 a 3,00: sus cámaras están mucho más cerca. |
| Title screen FOV | Lo mismo en la pantalla de título y sus menús, de 1,00 a 3,00. |

Izquierda y derecha cambian el valor. **Cada cambio se aplica al momento y se guarda en el `.ini`**; no hay que aceptar
nada. Si una resolución no se puede aplicar ahora (en Linux, una que el script todavía no agregó a Proton), la fila
dice «restart to apply» y se usará al reiniciar el juego. El FOV y la forma de la imagen pueden verse recién al volver
al juego.

## Configuración (`PiratesTweaks.ini`)

Todo se puede cambiar también desde el menú dentro del juego. El menú y el `.ini` siempre coinciden: un cambio en el menú se
escribe en el archivo al momento, y el archivo se lee al iniciar el juego. Si cambias la resolución en el menú de vídeo
del juego, el `.ini` también se actualiza, para que al reiniciar no vuelva la anterior.

```ini
[PiratesTweaks]
Resolution = auto
AspectRatio = auto
WorldFOV = 1.0
CutsceneFOV = 1.0
TitleFOV = 1.0
FixStutter = on
```

| Clave | Significado |
|---|---|
| `Resolution` | `auto` (la que tenga el juego) o `ANCHOxALTO`, por ejemplo `2560x720`. Solo se usa si cabe en la pantalla y el sistema la ofrece; si no, el juego arranca con la suya y el `.ini` no se toca. Así, si desconectas un monitor externo, el juego no queda con una resolución que la pantalla no admite. |
| `AspectRatio` | `auto` (según la resolución) o una forma fija: `16:9`, `21:9`, `32:9`, cualquier `ancho:alto` o un número como `2.37`. `21:9` es 64:27, la forma real de los monitores de 2560x1080 y 5120x2160. |
| `WorldFOV` | Multiplicador del campo de visión de la cámara mientras juegas, de 0.5 a 2.0 (el menú ofrece de 1,00 a 1,50). `1.0` = la cámara del juego. Los valores más altos alejan la vista. Depende del gusto y de la altura física de la pantalla: 1.2 va bien en una pantalla 32:9 de 1080 píxeles de alto, y una pantalla más alta con la misma forma puede no necesitar nada. |
| `CutsceneFOV` | Lo mismo en las cinemáticas, de 0.5 a 3.0. |
| `TitleFOV` | Lo mismo en la pantalla de título y sus menús, de 0.5 a 3.0. |
| `FixStutter` | `on` (predeterminado): el juego mantiene los fotogramas mientras precarga la siguiente zona. `off`: como el juego original. |

Una sección `[Debug]` con `LogCameras = on` anota en el log las cámaras con las que dibuja el juego, una vez por segundo.
Es solo para reportar errores y para desarrollo, y el log crece mientras está activa.

## Compilar desde el código fuente

En Arch / CachyOS:

```sh
sudo pacman -S mingw-w64-gcc python
make          # builds PiratesTweaks.asi
make dist     # dist/PiratesTweaks-1.0.zip: PiratesTweaks.asi, PiratesTweaks.ini, PiratesTweaks-launch.sh, README.md, README.es.md, LICENSE
```

En otros sistemas sirve cualquier toolchain MinGW-w64 i686. Todo pirates-tweaks está en `src/piratestweaks.c`.

## Cómo funciona (versión corta)

- El juego dibuja su HUD, sus menús y los efectos en pantalla como pequeños objetos 3D a través de la **cámara del
  mundo**. En pantallas panorámicas el juego estrecha el campo de visión de esa cámara (16:9 0.656, 21:9 0.586, 32:9
  0.516 rad), así que todos crecían, se salían de la pantalla o se alejaban de lo que les corresponde.
  El mod los devuelve a su aspecto de 16:9 con factores calculados a partir de la cámara en vivo:
  Ky = tan(fov/2) / tan(0.65625/2) para tamaños y alturas, Kx = Ky × ratio/(16/9) donde el juego ya comprime los
  anchos, y los textos en espacio de pantalla por (16/9)/ratio.
- Cada función de dibujo se intercepta en su entrada y solo corrige a los llamadores que lo necesitan (se eligen
  por dirección de retorno); todo lo demás queda como lo dibuja el juego.
- Menú: en la pausa, la fila se dibuja en la página de pausa del juego (id 2), antes de su última fila, y abre una
  página propia que se agrega a la tabla de páginas del juego. Esa página lee las mismas señales de izquierda, derecha,
  aceptar y volver que usa el juego, así que el manejo es el suyo. Los menús de la pantalla de título son otro sistema
  (widgets): ahí el mod agrega una entrada nueva con las propias funciones del juego, una copia de «Opciones», que abre
  la misma página.
- FOV: la proyección de todas las cámaras se arma en un solo lugar. El mod multiplica ahí el campo de visión, solo en
  las cámaras que dibujan la escena 3D, y elige el valor según dos indicadores del juego: pantalla de título y
  cinemática en curso.
- Tirones: mientras se precarga la siguiente zona, el limitador de fotogramas cambiaba su objetivo a 60 fps. Con un solo
  byte se elimina.
- Las correcciones se probaron primero en vivo sobre el juego en ejecución; el mod escribe el mismo código
  (`src/caves.h`, generado por `tools/research/dump_caves.py`) en el extremo vacío de la sección de código del
  ejecutable, y recalcula los factores de corrección cada vez que el juego fija su cámara del mundo. El código se
  descifra al iniciar (SteamStub): el mod espera a que aparezcan los bytes originales antes de parchear y no parchea
  nada si nunca coinciden.

Los detalles están en [docs/RESEARCH.md](docs/RESEARCH.md) (en inglés).

## Errores y colaboración

Si encuentras un error, algo que no funciona bien o un problema nuevo del juego, por ejemplo a tasas de FPS altas, abre
un [issue](https://github.com/MathiusSolis/pirates-tweaks/issues) en este repositorio. Ayuda mucho que indiques:
- en qué nivel y en qué momento ocurre;
- a cuántos FPS juegas, y si es en Windows o Linux;
- si también pasa sin el mod;
- el archivo de registro del mod (`PiratesTweaks.log`).

Si quieres corregirlo tú, las pull requests son bienvenidas. La idea es reunir las mejoras aquí, para que les sirvan a
todos.

## Relacionado

El mismo tipo de correcciones para otros juegos LEGO:
- LEGO Star Wars: The Complete Saga: [complete-tweaks](https://github.com/MathiusSolis/complete-tweaks).
- LEGO Star Wars II: [trilogy-tweaks](https://github.com/MathiusSolis/trilogy-tweaks).
- LEGO Star Wars (2005): [lsw-tweaks](https://github.com/MathiusSolis/lsw-tweaks).
- LEGO Indiana Jones: The Original Adventures: [indy-tweaks](https://github.com/MathiusSolis/indy-tweaks).
- LEGO Indiana Jones 2: The Adventure Continues: [indy-adventures-tweaks](https://github.com/MathiusSolis/indy-adventures-tweaks).
- LEGO Batman 2: DC Super Heroes: [lego-batman2-tweaks](https://github.com/MathiusSolis/lego-batman2-tweaks).
- The LEGO Movie Videogame: [lego-movie-tweaks](https://github.com/MathiusSolis/lego-movie-tweaks).
- LEGO Jurassic World: [lego-jurassic-world-tweaks](https://github.com/MathiusSolis/lego-jurassic-world-tweaks).
- LEGO Marvel's Avengers: [lego-marvel-avengers-tweaks](https://github.com/MathiusSolis/lego-marvel-avengers-tweaks).
- LEGO Marvel Super Heroes: [lego-marvel-super-heroes-tweaks](https://github.com/MathiusSolis/lego-marvel-super-heroes-tweaks).
- LEGO Harry Potter: Years 5-7: [lego-harry-potter-years-5-7-tweaks](https://github.com/MathiusSolis/lego-harry-potter-years-5-7-tweaks).
- LEGO Harry Potter Collection: [lego-harry-potter-collection-tweaks](https://github.com/MathiusSolis/lego-harry-potter-collection-tweaks).

## Créditos

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) de ThirteenAG.
- [SagaTweaks](https://github.com/rootBrz/SagaTweaks) de rootBrz (GPL-3.0), para LEGO Star Wars: The Complete Saga: el
  menú nativo sigue su método.
- Herramientas: Ghidra, capstone, gdb, perf, GNU binutils / MinGW-w64.

## Licencia

GPL-3.0-only, ver [LICENSE](LICENSE). LEGO, Pirates of the Caribbean y el juego pertenecen a sus respectivos
propietarios. Este repositorio no contiene archivos del juego.
