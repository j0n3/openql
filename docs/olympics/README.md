# Olimpiadas en OpenQL

Modo de servidor con pruebas cortas e independientes: saltos, velocidad, carreras, plataformas y eliminación. La gente entra y sale cuando quiere. No hay campeonato: cada ronda se puntúa sola, con su podio. El servidor guarda los **récords** y las **mejores marcas personales** de cada jugador, identificado por su SteamID.

Todo ocurre en un único mapa, el estadio `oly_stadium`. Tiene una zona para cada prueba, así que nunca hay que cambiar de mapa.

![Vista general del estadio](img/01-overview.jpg)

---

## 1. Empezar en dos minutos

### Jugar en local (Titan)

```
/home/j0n3/Games/openql-olympics/run.sh
```

Carga el estadio con el modo activado. En cuanto entras empieza la primera ronda.

### Montarlo en cualquier servidor

```
openql +set oly_enable 1 +map oly_stadium race
```

- El modo funciona sobre el **race**: la factory `race` del comando `map` pone `g_gametype 2`.
- `oly_enable` solo se aplica al cargar el mapa. Hay que ponerlo **antes** del `map`.
- Los clientes no necesitan nada especial: un Quake Live normal puede jugar. Solo el servidor lleva el código de las Olimpiadas.

### Servidor dedicado

Arrancar, parar, mandarle comandos y actualizar la instalación: [SERVER.md](SERVER.md). Los scripts están en `misc/olympics/server/`.

### Saltar directamente a una prueba

En la consola del servidor, o en la de cualquier jugador administrador (en una partida local vale tu propia consola):

```
oly_event padjump
```

Sin nombre, `oly_event` lista las pruebas disponibles en el mapa; en la consola del juego el tabulador completa su nombre.

Para que un jugador sea administrador sin rcon (O-47), pon una contraseña en el servidor (`set oly_adminPassword <clave>`, p. ej. en `server.cfg`) y que el jugador escriba en su consola `oly_login <clave>`. Lo es hasta que se va del servidor. El jugador del servidor local (listen server) y los admins de `access.txt` ya lo son sin login.

![Lista de pruebas en la consola](img/19-console-events.jpg)

---

## 2. Cómo es una ronda

Cada prueba es una ronda con estas fases:

| Fase | Duración (cvar) | Qué pasa |
|---|---|---|
| **Intro** | 15 s (`oly_introTime`) | Banner con el nombre y las reglas de la prueba, que también se escriben en el chat junto con los PB de todos los jugadores. Todos aparecen en la salida con el arma que toca. |
| **Práctica** | 30 s (`oly_practiceTime`) | Se puede probar libremente. Las marcas se ven pero no cuentan. Al final hay cuenta atrás 3-2-1. |
| **Competición** | 120 s (`oly_roundTime`) o lo que fije la prueba | Cuentan las marcas. Quien entra en mitad de una prueba de tandas o de eliminación espera como espectador a la siguiente. |
| **Podio** | 10 s (`oly_podiumTime`) | Clasificación de la ronda y medallas. Después empieza la siguiente prueba de la lista. |

Durante la ronda, arriba en el centro del HUD (donde el race tenía la caja "LAST TIME") hay un recuadro con la **cuenta atrás de la fase** en grande y, debajo, la prueba y la fase en pequeño ("Long jump - practice"). Entre rondas no sale. La pantalla de carga y el menú para unirse dicen "Olympics" en lugar de "Race".

### Cuenta atrás (O-40)

La cuenta atrás sale en las cuatro fases: `INTRO 0:12`, `PRACTICE 0:42`, `COMPETITION 1:30` y `PODIUM 0:08` (cuánto falta para la siguiente prueba). En las pruebas de tandas, durante la competición cuenta el reloj de cada tanda: `HEAT 2/3 GO IN 0:03` hasta el "GO" y `HEAT 2/3 0:14` mientras corre. En la eliminación es el tiempo máximo de la ronda (puede acabar antes, cuando queda uno). Con la partida en pausa, el tiempo se congela y sale `(PAUSED)`. En los últimos 10 segundos de la intro, la práctica y la competición se pone amarilla, y en los 3 últimos, roja.

El servidor solo manda cuándo acaba la fase, una vez por fase (en el configstring de la prueba actual, `CS_OLY_CUR`), y el cliente cuenta con su propio reloj, así que no gasta red. Un cliente viejo o un servidor de antes de O-40 no muestran la cuenta atrás, pero todo lo demás funciona.

### Clasificación con TAB (O-40)

TAB abre la clasificación de las Olimpiadas en lugar de la del race:

- **Título:** la prueba y la fase ("Long jump - competition (CPM)"; en el pentatlón, "Pentathlon 2/5: 100 m hurdles"), y debajo la cuenta atrás y el récord del servidor ("Record 8.45 m  Ann"; si solo hay marcas no verificadas, el mejor de ellas con "(unverified)").
- **Columnas:** puesto, jugador, la mejor marca de la ronda con su unidad (`MARK (m)`, `TIME (s)`…) y su marca personal (PB) en esa prueba. Quien aún no tiene marca sale al final sin puesto. Tu fila va resaltada en azul; los bots llevan "(bot)" y quien se ha ido con marca, "(left)".
- **Podio:** en la fase de podio, los puestos con medalla salen en oro, plata y bronce (con las mismas reglas que las medallas de verdad: sin bots y con `oly_minMedalPlayers`).
- **Pruebas por equipos:** en lugar del PB, el equipo de cada uno; los del mismo equipo comparten puesto y marca. No hay récord (no se guardan).
- **Pentatlón:** además de la marca y el PB de la prueba en curso, los puntos de cada una de las cinco pruebas (la que se juega, en amarillo, con los puntos que daría la marca que lleva cada uno) y el total, y la tabla va ordenada por el total. En el podio final la marca es el total.

El servidor manda esta tabla solo a quien la pide, una vez por segundo mientras tiene TAB pulsado (con la respuesta a `score`); sin nadie mirando, no cuesta nada. Caben unas 20 a 30 filas, según lo largas que sean.

![Banner de presentación de una prueba](img/16-hud-intro.jpg)

| Práctica | Listo para un intento |
|---|---|
| ![Práctica](img/17-hud-practice.jpg) | ![Listo](img/18-hud-ready.jpg) |

### Formatos

- **Intentos libres:** se repite tantas veces como se quiera durante la competición y cuenta la mejor marca. Es el formato de casi todas las pruebas.
- **Tandas:** todos salen a la vez. Los jugadores se colocan en la línea, quedan congelados, hay cuenta atrás y "GO". Se hacen varias tandas y cuenta la mejor. Ejemplo: `sprint`.
- **Eliminación:** el último que queda gana y la marca es el tiempo que aguantas. Ejemplo: `icefall`.

### Medallas

Oro, plata y bronce para los tres primeros de cada ronda. Hacen falta al menos `oly_minMedalPlayers` jugadores (2 por defecto) para que se repartan. En las pruebas por equipos la medalla es para todos los del equipo (O-33).

### Locutor (O-48)

Un locutor anuncia la ronda con frases grabadas (no es voz en tiempo real). El servidor manda a los clientes qué frases decir (`olyann <frase> ...`, unos pocos bytes) y el cliente las pone en cola en el canal del locutor, una detrás de otra, sin solaparse:

| Cuándo | Frase (en inglés) | A quién |
|---|---|---|
| Intro | "Next event:" y el nombre de la prueba (en una combinada, su nombre y el de la primera prueba) | todos |
| Práctica | "Practice round." | todos |
| Últimos 3 s de práctica | "Three.", "Two.", "One." | todos |
| Empieza la competición | "Go!" (eliminación: "Go! Last one standing!") | todos |
| Tandas | "Get ready." (primera), "Next heat.", "Final heat." (última), y "Go!" a los 3 s | todos |
| Quedan 30 s y 10 s | "Thirty seconds left.", "Ten seconds left." | todos |
| La plataforma se encoge | "The platform is shrinking!" | todos |
| Se acaba el tiempo | "Time's up!" | todos |
| Nuevo récord del servidor | "New server record!" | todos |
| Nueva marca personal | "New personal best!" | quien la hace |
| Nulo | "Foul! No mark." | quien lo hace |
| Eliminado | "You're out!" | quien cae |
| Podio | "Here are the results." (pentatlón al final: "The final results."; sin marcas: "No valid marks.") | todos |
| Medallas | "Gold medal!", "Silver medal!", "Bronze medal!" (sin medallas por falta de jugadores, el primero oye "You win!") | cada medallista |

Las vueltas son de una sola vuelta, así que no hay "última vuelta". Los bots no reciben frases.

- **Cvars del cliente:** `cg_olyAnnouncer` (1 por defecto; 0 lo calla) y `cg_olyAnnouncerLang` (`en` por defecto; `es` en castellano). El volumen es el del locutor de siempre, `s_announcerVolume`.
- **Sin spam:** una frase que ya está en cola, o que acaba de sonar (2,5 s), no se repite; una que lleva más de 4 s esperando se descarta; la cuenta atrás (3-2-1-Go) vacía la cola para no llegar tarde. Caben 8 frases en cola.
- **Ficheros:** `sound/oly/announcer/<idioma>/<frase>.wav` (22 kHz, mono, 16 bit) dentro de `oly_stadium.pk3`; el nombre de cada prueba es `ev_<prueba>.wav`. Si falta un clip en el idioma elegido se usa el inglés, y si tampoco está, silencio. Un servidor de antes de O-48 no manda nada, y un cliente viejo ignora el comando.
- **Voces:** se generan en un Mac con `say` (inglés: Daniel, en-GB; castellano: Mónica, es-ES) y `afconvert`: `misc/olympics/announcer/gen_announcer.py` (o `gen_announcer.py es` para un idioma). Los clips están en el repositorio (en Linux no hay `say`). Una prueba nueva necesita su clip en inglés: `check.sh` falla si falta alguno, o si el juego manda una frase sin texto en el script. Otro idioma: añadir su tabla de frases y nombres en el script.

### Fantasma (O-52)

Durante la intro y la práctica de una prueba, en la salida corre un **fantasma**: un jugador transparente (el brillo de la invisibilidad) que repite en bucle una carrera guardada, para ver cómo se hace. Es la del **récord del servidor** si la hay ("Record: Nombre 7,42 m"); si no, la **demostración de un bot** ("Demo: 5,80 m (Sarge)"). Al aparecer sale una línea en el chat con lo que es, y un cliente OpenQL pinta la etiqueta encima del fantasma.

- **No toca nada:** no es un jugador sino una entidad aparte. No choca, no se le puede disparar, no pasa puertas ni dianas ni meta, no tiene marca ni sale en la clasificación, y no hace falta nada nuevo en el cliente (un cliente viejo lo ve igual, sin etiqueta). Repite los saltos, los disparos (el fogonazo y el rayo del LG, no los proyectiles) y los jump pads. Lleva el modelo de un jugador conectado: el suyo si está, si no un bot, un espectador o cualquiera.
- **Cuándo:** `oly_ghost` 1 (por defecto) en la intro y la práctica, y desaparece al empezar la competición; 2, también en la competición, como liebre; 0, nunca. No sale en el podio, en las pruebas sin récords (eliminación, equipos) ni en las combinadas como tales (cada prueba del pentatlón tiene la suya). En las pruebas con vista en solitario (O-39) todos lo ven: es una demostración, no un rival.
- **Qué se guarda:** el servidor graba cada intento (20 muestras por segundo: posición, hacia dónde mira, animación, arma, saltos y disparos), desde que el jugador está listo en la salida (de la espera quieto, solo el último medio segundo) hasta su marca, y como mucho 2 minutos. Se queda con la carrera si es un **nuevo récord** del servidor (la de un SteamID verificado no la sustituye una sin verificar) o, para los **bots**, si mejora su demostración (práctica o competición). Las de los bots nunca son récords. Los jugadores sin SteamID (solo `cl_guid`) no tienen récord y no dejan fantasma.
- **Ficheros:** junto a los récords, en `olympics/ghosts/<prueba>-<huella de la clave>.ghost` (récord) y `...-bot.ghost` (demostración), con la misma clave que los récords (prueba, mapa o estación, física y reglas), así que solo se ve el fantasma hecho en las mismas condiciones. Binario, con versión y suma de control, de 64 KB como mucho (una carrera de 30 s ocupa unos 7 KB). Al leerlos se comprueba todo; uno roto o de otra clave se ignora con una línea `olympics: ghost <fichero> refused: <motivo>`. El nombre lo hace el servidor a partir de la clave: ningún jugador elige qué fichero se lee o se escribe, y los récords nunca leen un fantasma.
- **Borrar:** `oly_ghost_clear <prueba>` (consola del servidor o un administrador, O-47) vacía los fantasmas de esa prueba, de todos los mapas y reglas; el siguiente intento de un bot o el siguiente récord dejan uno nuevo.
- **Consola:** `oly_ghost_status` dice dónde está el fantasma y qué muestra; en el log, `Olympics: ghost saved demo|record|record-unverified <clave> <marca> <n> samples <bytes> bytes <nombre>`, `Olympics: ghost on <prueba> demo|record <entidad>`, `Olympics: ghost off <prueba>` y `Olympics: ghost clear <prueba> <n> files`.

---

## 3. Las pruebas

| Prueba (`oly_event`) | Qué hay que hacer | Marca | Arma | Formato |
|---|---|---|---|---|
| `longjump`: salto de longitud | Quieto en la bandera de salida y carrera de 40 m, con los saltos (hops, strafe jumps) que quieras. Cuenta el salto en el aire al pasar la línea; pisar en la línea o más allá antes es falta. Hay que caer dentro del foso, a la misma altura, sin volver a saltar. | metros desde la línea | guante | libre |
| `padjump`: salto con jump pad | Carrera de 20 m, pisas el jump pad (justo antes de la línea) y haces *air strafe* todo lo que puedas. | metros desde la línea | guante | libre |
| `strafe`: velocidad con strafe | Desde parado, la velocidad máxima que alcances en `oly_strafeTime` segundos (5). | m/s | guante | libre |
| `strafejump`: strafe jump | Desde la bandera, coges velocidad y pasas por la puerta, 124 m más allá. Cuenta la velocidad al cruzarla. Volver detrás de la salida anula el intento. | m/s | guante | libre |
| `rjhigh`: salto de altura con cohete | Un cohete desde el suelo. Cuenta el punto más alto sobre el despegue. | metros | lanzacohetes | libre |
| `timetrial`: contrarreloj 100 m | Quieto en el cajón de salida (3 m detrás de la línea), cruzar la salida y llegar a la meta lo antes posible. El reloj empieza en la línea. | segundos | guante | libre |
| `hurdles`: 100 m vallas | Igual que la contrarreloj, saltando 10 vallas. | segundos | guante | libre |
| `sprint`: final de velocidad | 100 m. Todos salen juntos al "GO" y se hacen 3 tandas de 20 s. | segundos | guante | tandas |
| `platforms`: plataformas de colores | 10 niveles de 10 plataformas sobre lava. Al completar un nivel se desbloquea el siguiente. | plataformas | ninguna | libre |
| `icefall`: plataforma de hielo | Echar a los demás a la lava con el guante. Los anillos de la plataforma se hunden con el tiempo. | segundos aguantados | guante | eliminación |
| `rjlong`: salto largo con cohete | Un cohete desde parado en la bandera; cuenta la distancia de la línea a donde caes. | metros desde la línea | lanzacohetes | libre |
| `rjdouble`: doble cohete en altura | Dos cohetes, el segundo en el aire, junto a una pared con escala. Cuenta el punto más alto. | metros | lanzacohetes | libre |
| `pcheight`: escalada con plasma, altura | Trepar una pared lisa con el plasma; cuenta lo más alto en 5 s. | metros | plasma | libre |
| `pctime`: escalada con plasma, tiempo | Trepar con el plasma a lo alto de una pared de 24 m. | segundos | plasma | libre |
| `pcledges`: escalada con plasma, repisas | Seis pisos con un agujero cada uno, alternando oeste y este; subir por los agujeros hasta arriba (30 m). | segundos | plasma | libre |
| `gjlong`: salto largo con granada | Carrera de 20 m y salto sobre la línea impulsado por una granada. | metros desde la línea | lanzagranadas | libre |
| `gjplatform`: plataformas con granada | Subir con saltos de granada a una plataforma de 8 m y luego a la de 16 m. | segundos | lanzagranadas | libre |
| `rpcombo`: cohete y plasma | Cruzar una franja de 16 m sin tocarla (salto con cohete) y trepar una pared de 20 m con el plasma. | segundos | cohete y plasma | libre |
| `rjtunnel`: túnel con cohetes | 128 m de túnel lo más rápido posible, con 5 cohetes. | m/s de media | lanzacohetes | libre |
| `slidelap`: vuelta deslizante | Una vuelta completa a una pista de suelo deslizante que rodea el estadio por fuera (unos 1278 m), pasando por los 21 puntos de control. Es un suelo de *slide*, no hielo: resbala, pero haciendo *strafe* sobre él se gana velocidad muy deprisa, sin saltar. | segundos | guante | libre |
| `tunnelplasma`: carrera en el túnel con plasma | Una vuelta al túnel que rodea el estadio bajo tierra (1278 m, 21 puntos de control), subiendo cuatro escalones de 4 m trepando con el plasma. | segundos | plasma | libre |
| `tunnelrocket`: carrera en el túnel con cohetes | La misma vuelta, con saltos de cohete. | segundos | lanzacohetes | libre |
| `tunnelbfg`: carrera en el túnel con BFG | La misma vuelta, con saltos de BFG. | segundos | BFG | libre |
| `bfgtube`: tubo BFG | Un tubo cerrado de 758 m que serpentea en el aire sobre el parque, con curvas anchas, una hélice de dos vueltas que sube 72 m y una larga bajada; más ancho y más estrecho a tramos (de 10 a 24 m). Con saltos de BFG, pasando 42 puntos de control. | segundos | BFG | libre |
| `bobsleigh`: bobsleigh | Bajar desde lo alto de una torre por un canal de hielo de unos 718 m, con curvas peraltadas, un tubo cerrado, un salto sobre un foso, bultos y agujeros con lava, hasta la meta abajo. | segundos | guante | libre |
| `halfpipe`: halfpipe | Un halfpipe de skate de 200 m de suelo deslizante, en cuesta abajo suave. Desde la plataforma de arriba, bajas de pared a pared hasta la meta en 45 s como mucho, haciendo *strafe* en el fondo para coger velocidad (el "pumping"). Cuenta el punto más alto sobre el suelo del tubo, menos lo que vuelvas cuesta arriba. | metros | guante | libre |
| `stackwall`: cohetes apilados, muro | 201 m de suelo de *slide* hasta la velocidad del cohete, 8 cohetes disparados hacia delante que viajan contigo y estallan a la vez contra un muro. Cuenta la velocidad con la que sales rebotado. | m/s | lanzacohetes | libre |
| `stackramp`: cohetes apilados, rampa | Lo mismo, contra una rampa de 45°. Cuenta la altura máxima de los pies sobre la pista. | metros | lanzacohetes | libre |

### Sin carrera desde atrás

Cada prueba con estación tiene una zona de salida cerrada por detrás (O-24): en el estadio, una pared azul con *playerclip* encima y dos tramos cortos a los lados. El juego comprueba lo mismo, por si alguien rodea la pared o la estación no tiene pared: en el salto de longitud, el jump pad y el strafe jump, ir detrás de la salida anula el intento; en la contrarreloj, las vallas y la práctica del sprint, el intento solo se arma quieto dentro del cajón de salida, y salir de él por detrás o por un lado lo desarma. La carrera más larga posible es, por tanto, la elegida para cada prueba:

| Prueba | Carrera, de la pared a la línea |
|---|---|
| `longjump` | 40 m (1280 u) |
| `padjump` | 20 m (640 u) hasta la línea; el jump pad marca la velocidad |
| `strafejump` | 124 m (3968 u) hasta la puerta |
| `timetrial`, `hurdles`, `sprint` | cajón de 3 m (96 u) detrás de la salida, y 100 m de carrera |
| `rjhigh`, `strafe` | sin estación: desde parado; la altura del cohete no gana nada con carrera |
| `rjlong`, `rjdouble` | ninguna: se dispara desde el círculo de la bandera (64 u); en `rjlong`, además, a menos de 5 m/s |
| `gjlong` | 20 m (640 u) |
| `pcheight`, `pctime`, `pcledges`, `gjplatform` | ninguna: se arma quieto en la bandera, al pie de la pared |
| `rpcombo`, `rjtunnel` | cajón de 3 m (96 u) detrás de la salida |

### Faltas

Cada prueba explica en pantalla por qué un intento no vale. Por ejemplo: "stepped over the line", "landed outside the pit", "one jump only" o "missed the gate". Un intento con falta no da marca. Te colocas de nuevo y vuelves a intentarlo.

### Vista en solitario (O-39)

En las pruebas individuales en las que todos salen del mismo sitio, cada jugador **solo se ve a sí mismo** durante la ronda (presentación, práctica y competición): los demás jugadores son invisibles, y también sus disparos (rayos del rail y del LG, impactos, cohetes, plasma, granadas y sus explosiones), sus pasos y el sonido de sus armas. Así nadie tapa a nadie en la bandera ni ve rayos ajenos cruzando el campo. Tus blancos ya eran solo tuyos (O-34). Los jugadores se atraviesan siempre en las Olimpiadas (`pmove_noPlayerClip 1`), así que tampoco se empujan.

- **Espectador que sigue a un jugador** (`follow`): ve exactamente lo que ve ese jugador: a él, sus disparos y sus blancos, y a nadie más.
- **Espectador libre** (sin seguir a nadie): ve a todos los jugadores y sus disparos (no sus blancos, como antes).
- **En el podio** todo vuelve a la normalidad y todos se ven. También se quita al cancelar la ronda, al cambiar de prueba con `oly_event`, al cambiar de mapa y cuando alguien se va; quien entra a mitad de ronda la tiene desde el primer momento.
- **Servidores de más de 32 plazas:** el servidor no admite la máscara de clientes ahí; cada jugador sigue viéndose solo a sí mismo, pero los espectadores no ven a nadie (los que siguen a un jugador lo ven en primera persona).

La tienen las siete pruebas de puntería (`flickrail`, `runrail`, `skeet`, `lgtrack`, `rocketmove`, `raildist`, `flyingtarget`), las nueve pruebas con armas (`rjlong`, `rjdouble`, `pcheight`, `pctime`, `pcledges`, `gjlong`, `gjplatform`, `rpcombo`, `rjtunnel`) y las tres carreras en el túnel (`tunnelplasma`, `tunnelrocket`, `tunnelbfg`, O-45). No la tienen las demás carreras, los saltos de movimiento, `icefall` ni las pruebas por equipos, donde ver a los rivales es parte del juego. En el pentatlón, cada prueba lleva la suya. `oly_status` dice `view solo, N hidden` mientras está puesta.

### Las plataformas de colores

Los niveles siguen los colores de los cinturones de kárate, de blanco a negro. Todos empiezan con un hueco de **256 u**, el más corto que ya no se puede saltar solo corriendo (sin strafe se llega a unos 252 u). Después, cada hueco es un porcentaje más largo que el anterior. Ese porcentaje y el tamaño de las plataformas suben con el nivel:

| Nivel | Color | Crece por plataforma | Huecos (u) | Plataforma (u) | Velocidad aprox. para el último |
|---|---|---|---|---|---|
| 1 | blanco | +1% | 256 → 280 | 128 | ~360 u/s |
| 2 | amarillo | +2% | 256 → 306 | 120 | ~400 |
| 3 | naranja | +3% | 256 → 334 | 112 | ~440 |
| 4 | verde | +4% | 256 → 364 | 104 | ~480 |
| 5 | turquesa | +5% | 256 → 397 | 96 | ~530 |
| 6 | azul | +6% | 256 → 433 | 96 | ~580 |
| 7 | rosa | +7% | 256 → 471 | 88 | ~640 |
| 8 | rojo | +8% | 256 → 512 | 80 | ~700 |
| 9 | oro | +9% | 256 → 556 | 72 | ~760 |
| 10 | negro | +10% | 256 → 604 | 64 | ~830 |

Las distancias salen de la física real del juego. Un simulador (`misc/olympics/stadium/jumpsim.c`) compila el `bg_pmove.c` del juego con un bot que hace strafe perfecto, y el diseño de los niveles comprueba que ese bot puede completar cada uno saliendo parado de la repisa (también con las físicas `vq3` y `cpm`: `jumpsim ... vq3`). Caer en la lava te devuelve al principio de tu nivel.

**Bots (O-51).** Encadenan *bunny hops*: corren hacia la siguiente plataforma y saltan al borde de la repisa, y al caer en una plataforma vuelven a saltar en el acto. En el aire miran dónde van a caer: si se quedan cortos hacen *strafe* para ganar velocidad, si se pasan frenan (piden moverse contra su velocidad), y de lado se mantienen en el centro. En una ronda completan los 10 niveles (100 plataformas) con VQ3 y con CPM.

![Nivel blanco](img/12-platforms-white.jpg)
![Nivel negro](img/13-platforms-black.jpg)
![Desde la repisa del nivel verde](img/14-platforms-ledge-green.jpg)

### Circuito y hielo (O-29)

Seis pruebas de tiempo, todas con salida en cajón (quieto dentro, el reloj empieza al cruzar la línea; O-24) y guante. Gana el menor tiempo. Los jugadores aparecen en la salida de la prueba cuando empieza su ronda.

| Prueba (`oly_event`) | Dónde | Qué hay que hacer | Faltas y penalizaciones | Tiempo de ronda |
|---|---|---|---|---|
| `run`: 200 m | Estadio: curva este y recta norte, calles 1 a 4 | Correr 200 m en sentido antihorario, de la salida en la curva a la meta de la recta norte (x -1600). | Saltar es falta (también en el cajón). Salirse de las calles 1 a 4 se salta una puerta: falta. | `oly_roundTime` |
| `bhopcurve`: curva de bunny hop | Parque, circuito (oeste) | Una S de tres calles: subir por la primera, dar la curva norte, bajar por la del medio, dar la curva sur y subir por la última hasta la meta. Cada curva tiene 5 puertas. Vale cualquier técnica (strafe, bunny hop). 207 m. | Saltarse una puerta es falta. | 180 s |
| `slalom`: slalom | Parque, circuito (centro) | Pasar los 10 postes, cada uno por el lado de su línea blanca (el primero por la izquierda y luego alternando), y cruzar la meta. 140 m. | Pasar un poste por el lado malo suma 2 s; tocar un poste suma 2 s (cada toque). | `oly_roundTime` |
| `obstacles`: obstáculos | Parque, circuito (este) | Subir 3 escalones (hay que saltarlos), saltar 3 huecos (3, 4 y 5 m), cruzar una viga de 50 cm, pasar agachado por un túnel bajo y llegar a la meta en la plataforma. 116 m. | Caer al foso te devuelve, quieto, al último punto de control (arriba de los escalones, tras los huecos, tras la viga); el reloj sigue. | 180 s |
| `iceline`: 100 m en hielo | Pista de hielo (oeste) | Salir de la alfombra de hormigón y recorrer 100 m de hielo hasta la meta. Vale todo: correr, strafe, saltar. | Ninguna aparte de las comunes. | `oly_roundTime` |
| `icecircuit`: circuito de hielo | Pista de hielo (este) | Subir por la primera calle, dar la horquilla, bajar por la del medio, dar la segunda horquilla y subir por la última hasta la meta. 220 m. | Saltarse una puerta es falta. | 180 s |

Cómo se mide: el tiempo desde que se cruza la línea de salida hasta la de meta, interpolado al instante del cruce, más las penalizaciones. Las puertas están en el fichero de estaciones (`gates`): cada una es un tramo de línea que hay que cruzar hacia delante; cruzar su plano a su lado cuenta como puerta fallada, y pasar una puerta posterior falla las que se hayan saltado. Volver detrás de la línea de salida anula el intento, como en la contrarreloj.

- **Hielo:** en el hielo no hay rozamiento: se acelera y se gira despacio, y no te paras solo. Por eso las dos salidas están en una alfombra de hormigón (en el hielo no se puede estar quieto). El strafe funciona como en el aire: moviendo el ratón y alternando izquierda y derecha se gana velocidad. Las líneas de meta son de pintura con agarre, así que están justo pasada la meta.
- **Bots:** corren el 200 m, la curva, el slalom y los 100 m en hielo yendo al centro de cada puerta, sin saltar (tiempos de unos 20,6 s, 20,6 s, 16,7 s y 9,8 s). Desde O-51 también hacen los obstáculos (van por el centro de la calle, que es donde está la viga; saltan ante la cara de un escalón y donde se acaba el suelo, y se agachan bajo el techo del túnel: unos 17 s) y el circuito de hielo (en el hielo piden moverse hacia la diferencia entre la velocidad que llevan y la que quieren, hacia la siguiente puerta a 300 u/s como mucho, y así giran lo antes que el hielo deja: unos 26 s).

### Vuelta deslizante (O-44)

`slidelap`: una vuelta a una pista cerrada de suelo deslizante que rodea el estadio por fuera, en la explanada entre la fachada y los muros de cielo. Gana el menor tiempo. Ronda de 240 s.

- **El suelo desliza y acelera** (O-44b): es `surfaceparm slick` (sin rozamiento), pero no es hielo. En un *slick* normal el suelo acelera como el aire (`pm_airaccelerate` 1) y la velocidad sube muy despacio, así que se sentía como hielo. Durante la ronda de esta prueba el juego pone `pmove_SlickAccel 4` hasta 2000 u/s (`pmove_SlickAccelSpeed`), como los suelos de *slide* de los mapas de carreras: haciendo *strafe* sobre el suelo, ratón y A/D a la vez, **se gana velocidad muy deprisa**; manteniendo solo adelante, mirando al frente, no se gana nada. Pasadas las 2000 u/s acelera como un *slick* normal. Al acabar la ronda vuelve a 0, así que el hielo de las otras pruebas sigue igual.
- **VQ3 y CPM:** en el suelo deslizante las dos físicas son idénticas (CPM solo cambia la aceleración y el control en el aire). Medido con la física del juego (`misc/olympics/stadium/slidesim.c`, un bot con el mejor *strafe* en cada paso, desde 320 u/s): con el suelo de *slide* llega a 951 u/s en 1 s, 1583 en 3 s, 2007 en 5 s y 2243 en 10 s; con el *slick* de antes eran 844 en 3 s y 1459 en 10 s. Solo adelante y mirando al frente se queda en 320; saltando todo el rato, 883 (VQ3) y 920 (CPM) en 5 s. Saltar nunca es lo más rápido.
- **El cliente predice igual:** `pmove_SlickAccel` y `pmove_SlickAccelSpeed` van a los clientes en `CS_PMOVEINFO` con los demás `pmove_*`, y el código de movimiento (`bg_pmove.c`) es el mismo en servidor y cliente.
- **Récords:** la prueba pasa a la versión 2 (los tiempos con el *slick* lento empiezan de cero), y la clave de sus récords lleva los dos valores (si el servidor tuviera otros, no se guardan marcas).
- **La pista:** sigue el óvalo del estadio, 20 m de ancho (de 4800 a 5440 u del eje del óvalo): dos rectas de 144 m y dos curvas amplias (de 150 a 170 m de radio) donde se sigue ganando velocidad. La vuelta va en sentido antihorario, como las carreras del estadio: hacia el este por la recta sur, curva este, hacia el oeste por la recta norte, curva oeste y de vuelta a la recta sur. Sobre la línea central, de la salida a la meta, son **40890 u (1278 m)**; por el interior, unos 1218 m.
- **El aspecto:** asfalto gris oscuro liso (`textures/oly/slick`), cuatro calles separadas por líneas amarillas, líneas blancas en los bordes y filas de chevrones amarillos en las rectas que marcan el sentido de la vuelta. Todas las marcas deslizan también: nada en la pista frena.
- **Curvas peraltadas:** el borde exterior sube 352 u (unos 29°) con una transición suave (coseno) de 8 segmentos al entrar y al salir. A mucha velocidad se sube por el peralte en vez de chocar con el muro. No hay rampas para saltar.
- **Muros:** uno bajo por dentro (2 m) y otro por fuera (3 m sobre el borde del suelo), con *playerclip* encima de los dos hasta unos 24 m sobre la pista: no hay forma de salirse ni de atajar.
- **Salida y meta**, en la recta sur: el cajón de salida (3 m de hormigón, con agarre, para poder estar quieto) detrás de la línea de salida, y delante de él 12 m más de hormigón donde se para quien termina. La meta es la línea blanca justo antes de ese hormigón, así que la vuelta es el óvalo entero menos esos 15 m. La parte de carrera desliza de punta a punta.
- **Puntos de control:** 21 puertas que ocupan todo el ancho de la pista (2 en la recta sur, una cada 22,5° en cada curva, 3 en la recta norte), en el fichero de estaciones. Hay que cruzarlas todas, en orden y hacia delante; saltarse una es falta. Volver detrás de la salida anula el intento solo antes de la primera puerta: después, media vuelta queda "detrás" de la línea de salida (`.lap` en la tabla de pruebas).
- **Cómo se llega:** un pad morado en el vestíbulo, junto a los del parque, lleva al cajón de salida; otro igual, en un entrante del muro exterior junto al hormigón, devuelve al vestíbulo. Al empezar la ronda todos aparecen en el cajón.
- **Sin vista en solitario:** como las demás carreras, los jugadores se ven; se atraviesan (`pmove_noPlayerClip 1`) y la salida ocupa los 20 m de ancho, así que nadie tapa a nadie.
- **Bot:** sale del cajón y hace *strafe* deslizándose, sin saltar: pide moverse en ángulo con su velocidad, hacia el lado al que quiere girar (la siguiente puerta, o la de después cuando está cerca), y así gana velocidad hasta 1100 u/s; a partir de ahí solo gira. Con el suelo de *slide* llega antes a esa velocidad: tarda unos 35,7–36,3 s con VQ3 y 35,8 s con CPM (antes 41,4 y 37,4); `smoke.sh` lo comprueba.
- Las torres de focos, que estaban en las diagonales justo donde pasa la pista, se han alejado del estadio (`bowl.FLOOD_D`).

### Carreras en el túnel (O-45)

`tunnelplasma`, `tunnelrocket` y `tunnelbfg`: una vuelta a un túnel que rodea todo el estadio bajo tierra, cada una con un arma (plasma, lanzacohetes o BFG) con munición infinita. Gana el menor tiempo. Categoría `tunnel` (entran en `all`). Rondas de 300 s la de plasma y 240 s las otras dos.

- **El túnel** (`venues/tunnel.py`) va justo debajo de la vuelta deslizante y sigue su óvalo: 20 m de ancho (de 4800 a 5440 u del eje del óvalo) y 16 m de alto, con el suelo 41 m bajo el césped. Está por debajo del suelo del sótano, así que no comparte espacio con el sótano ni con nada más: tiene su propio casco (suelo, techo y muros) y solo se entra por el teletransporte. La vuelta es como la deslizante: sentido antihorario, salida y meta en la recta sur, **1278 m** sobre la línea central.
- **Cuatro escalones:** un tramo elevado 4 m en cada recta (40 m de largo) y otro en el vértice de cada curva (30°, unos 84 m), de pared a pared, con la cara pintada a franjas de precaución. Saltando no se sube: hay que trepar la cara con el plasma o saltar encima con un cohete o un BFG. Al final de cada tramo se baja de una caída de 4 m (las caídas no hacen daño).
- **Aspecto:** suelo de chapa estriada, muros de hormigón con un remate azul, techo de hormigón oscuro y una fila de lámparas en el centro del techo, una cada 18 m (luces puntuales bajo paneles que brillan pero no iluminan por sí mismos). Los tramos elevados son de chapa lisa. El cajón de salida y el espacio para frenar son de hormigón.
- **Reglas:** las de la vuelta deslizante (`.lap`): quieto en el cajón de salida (3 m detrás de la línea), el reloj empieza en la línea de salida; hay que pasar las 21 puertas en orden y hacia delante (saltarse una es falta) y la meta está justo detrás del cajón. Volver detrás de la salida antes de la primera puerta anula el intento.
- **Arma:** solo la de la prueba (y el guante), con munición infinita. Los disparos propios empujan pero no quitan vida (sin daño propio, como en `rjhigh`), así que nadie muere; empujar con otra cosa es falta. Funcionan con VQ3 y CPM: en VQ3 el plasma empuja menos, pero 4 m se trepan bien (`pcledges` sube tramos de 5 m).
- **Vista en solitario** (O-39): no ves a los demás ni sus disparos. Con cohetes y BFG la salpicadura y los proyectiles de otros por todo el túnel molestarían.
- **Cómo se llega:** un pad naranja en el vestíbulo (x -3776, y 896, junto al de la vuelta deslizante) lleva al cajón de salida; otro igual, en un entrante del muro exterior junto al hormigón, devuelve al vestíbulo. Al empezar la ronda todos aparecen en el cajón.
- **Bots** (un piloto para las tres): van hacia la siguiente puerta (o la de después cuando están cerca). Con cohete y BFG hacen un salto en cada aterrizaje, de espaldas y mirando al suelo, como en `rjtunnel`, y ante la cara de un escalón saltan mirando abajo y disparan a sus pies para subir en vertical. Con plasma van de espaldas, sin saltar, disparando al suelo detrás de los pies (cada bola los empuja) y en cada escalón trepan la cara como en `pcledges`. Tiempos: plasma unos 50 s en CPM y 85–97 s en VQ3; cohete 41 s y 56 s; BFG 44 s y 50 s. `smoke.sh` los comprueba (salvo en la pasada con la configuración de Steam).

### Tubo BFG (O-58)

`bfgtube`: una carrera de salida a meta por un tubo cerrado que serpentea en el aire sobre la segunda fila del parque (columna este, `venues/bfgtube.py`), con el BFG y munición infinita. Gana el menor tiempo. Categoría `tunnel`. Rondas de 240 s.

- **El tubo:** sección de decágono, de 10 a 24 m de ancho, que se estrecha y ensancha poco a poco. Sale al sur a 3 m del suelo hacia el norte, hace una S ancha (bajando y subiendo), entra por abajo en una hélice de dos vueltas (radio 29 m, sube 36 m por vuelta), sale arriba hacia el sur y baja por el lado este con otra S hasta la meta, con el suelo a 52 m de altura, al este de la salida. **758 m** de la salida a la meta por la línea central. Está cerrado: los extremos tienen tapa y solo se entra por el teletransporte.
- **Reglas:** las de las carreras del túnel (`.lap`, porque el tubo vuelve a pasar por detrás de la línea de salida): quieto en el cajón de salida (3 m), el reloj en la línea; 42 puertas cada 18 m, cada una cubre todo el tubo; saltarse una es falta. Disparos propios sin daño; empujar con otra cosa es falta. Vista en solitario.
- **Salida y meta:** tramos rectos y estrechos con suelo plano. El de meta tiene 10 m de ancho para que cualquiera que vuele por él cruce la línea (que cuenta 4 m por encima y por debajo de su punto); detrás de la meta, 16 m para frenar y el final del tubo es un teletransporte al vestíbulo.
- **Cómo se llega:** un pad verde lima en el vestíbulo (x -3776, y -1120) lleva a la parcela; allí, a la izquierda de la llegada, otro pad igual lleva al cajón de salida.
- **Bot:** el piloto de las carreras del túnel; dentro del tubo va hacia la siguiente puerta (o la de después a menos de 10 m) y hace un salto de BFG de espaldas en cada aterrizaje: unos 45–48 s en CPM y 37–42 s en VQ3. `smoke.sh` lo comprueba con las carreras del túnel.
### Bobsleigh (O-57)

`bobsleigh`: un canal de hielo (`textures/oly/ice`, sin rozamiento) que baja en zigzag desde una torre de unos 76 m en el parque (segunda fila, columnas 3 y 4) hasta el suelo. Salida en cajón arriba de la torre, como la contrarreloj; gana el menor tiempo. Ronda de 180 s.

- **El recorrido:** unos 718 m sobre la línea central. Una S suave, cuatro rectas de este a oeste y tres horquillas de 180° peraltadas (34°), la segunda dentro de un **tubo cerrado**. En las rectas hay **bultos** naranjas que ocupan media pista (hay que esquivarlos), **agujeros con lava** a un lado o en el centro, y en la tercera recta un **salto** sobre un foso de lava. La pista mide 26 m de ancho, con paredes de 12 m que suben más en el lado exterior de las curvas y *playerclip* encima: no se puede salir.
- **La lava:** caer en un agujero o en el foso te devuelve al último punto de control (o a la salida), empujado pista abajo, y el reloj sigue. Saltarse un punto de control es falta. Como el canal pasa por detrás de la línea de salida, es una vuelta (`lap`): volver detrás de la salida solo anula el intento antes del primer punto de control.
- **Cómo se juega:** la gravedad hace casi todo. En el hielo solo se gira de lado: A y D con el ratón llevan el trineo; con *strafe* se va más rápido. Al final, una pista de frenado con agarre y dos pads: uno vuelve a la torre y otro al vestíbulo. Al canal se llega por el pad turquesa del vestíbulo.
- **Medido** con la física del juego (`misc/olympics/stadium/bobsim.c`, sobre los brushes del canal): el bot 27,3 s (VQ3) y 24,2 s (CPM); sin *strafe*, solo girando, 31,4 y 31,9 s; con *strafe* a cualquier velocidad, 26,1 y 24,0 s. Nadie sale por encima de las paredes. Sin tocar nada (solo la gravedad) se llega en CPM en 35 s.
- **Bots:** siguen la línea del canal guardada en la estación (`path`, que esquiva agujeros y bultos), corrigiendo su deriva lateral y haciendo *strafe* hasta 1100 u/s.
### Cohetes apilados (O-56)

`stackwall` y `stackramp`, en la segunda fila del parque (columna 1, `venues/stack.py`): dos pistas paralelas de 20 m de ancho hacia el norte, cada una con su cajón de salida de hormigón, 201 m de suelo de *slide* (el de la vuelta deslizante, O-44b) y, al final, una zona de 12 m pintada a franjas amarillas antes de un muro de 32 m (`stackwall`, la pista oeste) o del pie de una rampa de 45° y 16 m (`stackramp`, la este). Junto a la rampa hay una escala de altura hasta el cielo: franjas de 2 m hasta 64 m y de 8 m por encima.

- **La idea:** el suelo de *slide* acelera mientras vas más despacio que un cohete (900 u/s con VQ3, 1000 con CPM; `.slickAccelSpeed` es `OLY_SLICK_ROCKET_SPEED`) y a partir de ahí solo deja ganar como en el aire. A esa velocidad, los cohetes que disparas hacia delante viajan contigo, unos 19 u por delante de tu cara: todos los de la carrera van juntos y estallan a la vez al llegar al muro o a la rampa, y cada uno empuja casi al máximo (500 u/s con VQ3, 550 con CPM).
- **Reglas:** quieto en el cajón, sales por la línea; 8 cohetes por intento, sin daño propio ni de caída. Lo de antes de la zona no cuenta (puedes impulsarte con cohetes si quieres): el primer impacto de un cohete tuyo estando dentro de la zona empieza la medida. Muro: la mayor velocidad horizontal alejándote del muro en los 0,4 s siguientes. Rampa: el punto más alto de los pies sobre la pista hasta que empiezas a caer. Un cohete disparado después de ese primer impacto es falta; los que ya iban en el grupo cuentan aunque lleguen un poco después.
- **Técnica:** *strafe* hasta la velocidad del cohete, mirar recto por la pista, disparar los 8 en cuanto el lanzador esté listo y no tocar nada más. Si llegas al muro un instante antes que tu grupo de cohetes, estallan pegados a ti y empujan al máximo.
- **Vista en solitario** (cada uno ve sus cohetes). Pads rosas: uno en el vestíbulo (x -3776, y -896) lleva a la llegada, entre las dos pistas; uno al lado de cada pista, 24 m antes del final, devuelve a su cajón de salida.
- **El cielo:** para que quepa cualquier salto, el techo del mapa (`kit.ZSKY`) sube de 4096 a 16384 u (512 m): 8 cohetes a 550 u/s, todos hacia arriba, más los ~500 u/s de subir la rampa, darían unos 15000 u (469 m). El bot llega a 37–108 m.
- **Bot:** se arma en el cajón, hace *strafe* sobre el *slide* hasta la velocidad del cohete, mira recto, corrige la deriva lateral con las teclas y dispara cada cohete en cuanto puede. Marcas: muro 72,7–117,1 m/s con CPM (7 cohetes: el octavo no le cabe) y 79,7–117,1 m/s con VQ3 (8); rampa 37–108 m con CPM y 41–68 m con VQ3.

### Pruebas de puntería (O-32, O-34)

En el campo de tiro del parque (parcela oeste). Munición infinita salvo donde se dice. Cada jugador ve y dispara solo a sus propios blancos (discos rojos y blancos del tamaño de su zona de impacto, centrados en ella: 14 u de radio salvo donde se dice); los disparos de otros nunca cuentan. Quien sigue a un jugador como espectador ve sus blancos. Un acierto suena (el pitido de acierto, `cg_hitBeep` 1 a 3 o 10) y hace un pequeño destello en el blanco. Un cohete o una granada que pasa por un blanco explota en él (espoleta de proximidad). Salvo en *run and rail*, se tira desde un **puesto**: un cuadrado blanco con la bandera de salida. Te quedas quieto en él medio segundo y empieza el intento; el primer blanco sale 1 s después (2 s en el skeet), y el reloj o la cuenta empiezan con él, así que esperar no da ventaja. **Salir del puesto** (más de 2 m) es falta: el intento no da marca. Un intento que dura más de 90 s se anula. Todas tienen la vista en solitario (O-39): no ves a los demás tiradores ni sus disparos. **Recorrido nuevo en cada ronda** (O-49): los blancos que se mueven (`lgtrack`, `rocketmove`, `flyingtarget`), los platos del skeet (qué lanzamiento sale en cada turno y de qué caseta) y el orden del flick rail cambian en cada ronda, y la práctica tiene el suyo, distinto del de la competición. Dentro de una ronda todos los jugadores (y todas las mangas) tienen exactamente el mismo. El recorrido nuevo se queda en la zona del de siempre, con la misma velocidad, la misma longitud de vuelta (±3 %) y los mismos giros (±20 %), así que las marcas siguen siendo comparables con los récords. `oly_targetSeed` fija la semilla para repetir una ronda.

| Prueba (`oly_event`) | Qué hay que hacer | Cómo se mide | Faltas y penalizaciones | Arma |
|---|---|---|---|---|
| `flickrail`: flick rail | 10 blancos salen de uno en uno a tu alrededor (de 16 sitios en un arco de 150° a 16 m, a varias alturas), 3 s cada uno. Cada uno sale a 40° o más del anterior, 0,3 s después de acertar el anterior. | segundos del primer blanco al último, más penalizaciones (menos es mejor) | disparo que no da: +0,5 s; blanco que se va sin acertar: +1 s; salir del puesto | railgun |
| `runrail`: correr y rail | Quieto en el cajón de salida (3 m), cruzas la salida y corres 200 m hasta la meta por una calle roja con paredes bajas. Hay 18 blancos repartidos por la calle, a los dos lados y a distintas alturas; dos están pasada la meta (hay que darles antes de cruzarla). **Seis están dentro de una vitrina de cristal** abierta solo por detrás (O-42): el cristal para el rail, así que mientras corres hacia ella no le puedes dar; pásala, date la vuelta y dispárale por detrás (o en diagonal por detrás). Las vitrinas son sólidas: se rodean. | segundos de la salida a la meta, más penalizaciones | cada blanco aún en pie al cruzar la meta, con cristal o sin él: +3 s; volver detrás de la salida anula la carrera | railgun |
| `skeet`: skeet | 20 platos, uno cada 2,5 s, salen de las dos casetas (10 de cada una, en un orden nuevo cada ronda) y cruzan el campo por delante; cada uno vuela 1,5 s. | platos acertados de 20 | salir del puesto | railgun o escopeta, a elegir |
| `lgtrack`: seguimiento con LG | Un blanco se mueve 10 s delante de ti (a 14 m, de lado a lado, subiendo y bajando, a 300 u/s). | % de esos 10 s con el rayo encima: celdas que aciertan de las 200 que dispara el LG en 10 s (no disparar cuenta como fallar) | salir del puesto | lightning gun |
| `rocketmove`: blanco móvil | 10 cohetes contra una bola (radio 24) que rueda por el suelo a 32 m (a 256 u/s, con giros). Un cohete que llega a la bola explota en ella. | puntos: cada cohete da hasta 10 según lo cerca que explote de la bola (10 encima, 0 a 120 u o más); máximo 100 | salir del puesto | lanzacohetes, 10 cohetes |
| `raildist`: tiro largo | Blancos de uno en uno, cada uno 16 m más lejos: de 24 m a 200 m (12 blancos), 4 s cada uno; crecen con la distancia (radio 14 el primero, 2 más cada uno: 36 a 200 m). Un disparo por blanco. | metros del blanco más lejano acertado (la distancia por la calle, no la lateral) | el primer fallo o blanco que se va termina el intento; fallar el primero es falta | railgun |
| `flyingtarget`: blanco volante | Un blanco (radio 20) vuela en bucle sobre el campo, de 10 a 20 m de altura, a 420 u/s, durante 30 s. | aciertos en 30 s: rail, o cohete que explota en él (la salpicadura cerca no cuenta) | salir del puesto | railgun y lanzacohetes |

Las líneas blancas de la calle de tiro largo están cada 16 m, a la distancia de cada blanco. Los blancos están a la altura de los ojos de alguien de pie donde se puede, para que los bots puedan jugar. *Run and rail* cambió en O-42 (200 m, 18 blancos, seis tras cristal): su versión es la 2, así que los récords de la calle de 64 m ya no cuentan. Cada vitrina tiene 80 u de ancho y el blanco queda 16 u por dentro de su boca: desde la calle se le da en cuanto estás algo más de 3 m por detrás de ella.

**Bots.** Un bot gira y mira arriba o abajo hacia el blanco (O-34). Juegan `flickrail`, `raildist` (con un error de puntería según su nivel), `lgtrack` (sigue el blanco), `skeet` (rail), `flyingtarget` y, desde O-51, `rocketmove` (con cohetes, adelantando el tiro: unos 80 puntos en CPM y 60–70 en VQ3) y `runrail` (corre por el centro de la calle mirando al blanco que ve más atrasado, se da la vuelta para los de las vitrinas una vez pasados, y dispara sin parar de correr).

### Halfpipe (O-55)

`halfpipe`: en la segunda fila del parque, al norte de la primera (parcela oeste, pad rosa del vestíbulo, que te deja en la plataforma de salida). Un tubo en U de 200 m que baja hacia el norte, del mismo suelo deslizante que la vuelta deslizante (`pmove_SlickAccel 4` hasta 2000 u/s durante la ronda). Gana la mayor altura. Ronda de 180 s.

- **El tubo:** fondo plano de 24 m, y a cada lado 9 tiras planas de 4 m, la primera a 9°, la siguiente a 18°, y así hasta 81°; después la pared vertical hasta el borde (*coping*), a 40 m sobre el fondo. De borde a borde, 71 m. El suelo baja 12 m en los 200 m (3,4°). Arriba, al sur, una plataforma de hormigón (con agarre) es la salida; abajo, 20 m de hormigón frenan y un pad rosa te sube otra vez a la plataforma. Encima de las paredes hay *playerclip* hasta el cielo: no se puede salir por arriba.
- **Por qué tiras de 9°:** el movimiento de Quake (`bg_slidemove.c`) trata dos planos que forman menos de 8,1° como uno solo: un jugador apoyado en una tira que choca con la siguiente se queda clavado en la arista. Con tiras más finas (16 de 5,3°) el simulador se queda atascado a 9 m de altura. Hasta 45° (la quinta tira) las paredes son suelo: ahí el *slide* sigue acelerando.
- **Cómo se mide:** desde que cruzas la línea de salida hasta que cruzas la de meta (o se acaban los 45 s: falta), la altura de los pies sobre el suelo del tubo justo debajo (el suelo baja, así que se mide sobre el suelo de ese punto, no sobre la salida). Cuenta el punto más alto. Por encima del *coping* sigues dentro del tubo (el *clip*) y también cuenta. **Volver cuesta arriba penaliza:** cada metro que te deslizas hacia la salida (a lo largo del tubo) se resta de la altura; volver detrás de la línea de salida anula el intento. Al acabar, la consola dice la altura y los metros restados.
- **Técnica:** el suelo deslizante solo acelera con *strafe* (ratón y A/D a la vez), y solo donde es suelo: el fondo y las paredes hasta 45°. En cada pasada por el fondo, *strafe* hacia la pared a la que vas; en la parte empinada y en el aire, suelta y deja que la pared te devuelva. Sin *strafe* no se sube: 1 m.
- **Medido** (`slidesim.c pipe`, la física del juego en el mismo tubo, pasos de 8 ms): el bot del juego sube 12 m en 5 s, 23 m en 10 s, 34 m en 20 s y **34,6 m (VQ3) / 34,7 m (CPM)** al llegar abajo en 28 s; el mejor *strafe* paso a paso, 52,7 m (VQ3) / 53,6 m (CPM) en 38 s. En el suelo las dos físicas son iguales; CPM solo cambia el aire.
- **Bots:** salen de la plataforma a 45° del eje, hacen *strafe* en la parte que es suelo hacia la pared a la que van (y un poco hacia abajo, unos 200 u/s), sueltan en el aire, y al acabar se dejan llevar hasta abajo y vuelven a la salida. En el juego (smoke): 31,9 m con VQ3, 32,8–35,2 m con CPM.

### Saltos de movimiento (O-30)

En la parcela de saltos del parque (la del medio, pad amarillo del vestíbulo). Sin armas (guante). Las cuatro pruebas tienen su salida con bandera; en las tres de pista hay una pared azul detrás (O-24). Después de un intento, si te quedas quieto 2 s lejos de la salida (en el foso, al pie de la torre), vuelves a ella solo. La física del servidor (`vq3` o `cpm`) cambia mucho estas pruebas, y sus récords se guardan aparte.

| Prueba (`oly_event`) | Qué hay que hacer | Cómo se mide | Faltas | Técnica |
|---|---|---|---|---|
| `circlejump`: circle jump | Quieto en la bandera, 2 m detrás de la línea blanca (con la pared 2 m detrás), y **un solo salto**: la primera vez que dejas el suelo. Como mucho 8 m de movimiento desde que se arma el intento (se cuenta todo lo que te mueves, así que dar vueltas no sirve). | metros de la línea a donde caes | pisar la línea o pasarla antes de saltar; más de 8 m de movimiento; dejar el suelo sin saltar; caer fuera del foso o a otra altura; volver a saltar al caer; volver detrás de la salida | ponte de lado, pulsa adelante y strafe hacia la línea mientras giras 90° con el ratón, y salta justo antes de la línea |
| `rampjump`: salto en rampa | Carrera de 24 m (con los saltos que quieras), subes una rampa de 16 m que sube 6 m (20,6°) y saltas desde su borde de arriba. | metros del borde a donde caes, en el foso de arena (60 m, una línea cada metro) | despegar desde la pista y no desde la rampa; pasar el borde por un lado; rodear la rampa; caer fuera del foso; volver a saltar al caer; volver detrás de la salida | salta cerca del borde. Con `cpm` la pendiente se suma al salto (*ramp jump*) y se llega mucho más lejos; con `vq3` el salto es siempre de 270 u/s |
| `trampoline`: camas elásticas | Corres hasta el primero de 5 jump pads (cada 20 m) y vas de uno a otro. Cada pad te lanza 8 m de alto y te deja **a unos 5 m del siguiente** (largo o de lado, nunca corto): hay que corregir en el aire. Después del quinto, caes en la diana. | puntos según la distancia al centro de la diana: 10 en el círculo central (1 m de radio), uno menos por cada anillo de 1 m, hasta 1 en el décimo | tocar el suelo antes de la diana; saltarse un pad; caer fuera de los anillos | en el aire, mantén una tecla de movimiento hacia el pad: te desplazas hacia allí (en `vq3` frenas y te mueves de lado, pero no aceleras hacia delante) |
| `drop`: caída controlada (O-59) | Desde lo alto de una torre de 73 m, bajas por **8 cúpulas** (medias esferas), cada una unos 7,5 m más abajo y más pequeña (de 8 m a 4,5 m de diámetro), alternando a un lado y a otro. Solo el casquete amarillo de cada cúpula sostiene (hasta 45° de su cima); en los lados blancos resbalas y caes. **Las caídas quitan vida**: cuanto más lejos de la cima caes, más bajas y más fuerte llegas. | segundos desde que dejas la torre hasta que caes en la última cúpula (menos es mejor) | caer en cualquier otro sitio (el suelo, el lado de una cúpula, saltarte una), una caída que quite vida, quieto 5 s o 60 s sin acabar: sin marca | cae cerca de cada cima y sigue corriendo hacia la siguiente sin pararte; nunca saltes. Parar, recolocarse en la cima y volver a salir cuesta unos 5 s en total (jumpsim) |

**Bots.** Corren las cuatro: en el circle jump, un salto normal desde parado; en la rampa, la carrera y un salto cerca del borde; en las camas elásticas y la torre, corrigen en el aire hacia el siguiente pad o cúpula (en la torre, además, corren de cúpula en cúpula sin pararse).

### Pruebas con armas: cohete, plasma y granada (O-31)

Se juegan en la torre y el campo de cohetes del parque olímpico (pad naranja del vestíbulo). En todas el daño propio está activado: la salud y la armadura son parte de la prueba y se rellenan antes de cada intento. Las caídas no hacen daño. Funcionan con las dos físicas (`oly_physics`): el cohete, el plasma y la granada cambian con ellas (VQ3: los de Quake 3, cohete con salpicadura 100, empuje 1, tope 200; CPM: los del factory race de Quake Live, cohete con 84, 1,1, tope 160, plasma con empuje propio 1,3 y radio 32, granada a 800). En VQ3 el plasma empuja menos que la gravedad: una escalada perfecta llega a unos 13 m y `pctime` (muro de 24 m) es probablemente imposible (ver "Estado"). Bots (O-36): juegan `rjlong` (van a la bandera, se quedan quietos, se dan la vuelta, miran al suelo, saltan y disparan, y en el aire miran al campo: unos 11 m en VQ3 y 12 m en CPM) `rjtunnel` (cruzan la línea corriendo y hacen un salto con cohete en cada aterrizaje mientras les quedan cohetes: unos 18 m/s en VQ3 y 26 m/s en CPM) y, desde O-43, `pcledges` (van a la pared bajo el siguiente agujero, se paran, trepan por él con el plasma y salen al piso de al lado: arriba en unos 10 s en CPM y 11 s en VQ3). Desde O-51 juegan todas: `rjdouble` (un cohete al suelo y, cerca de lo alto, otro a la pared bajo los pies), `pcheight` y `pctime` (se paran al pie de la pared y trepan con el plasma), `gjlong` (una granada en la línea y una carrera para estar encima cuando explota), `gjplatform` (una granada al pie de cada pared, de pie donde va a explotar y un salto justo antes) y `rpcombo` (un salto con cohete sobre la franja y luego cohete y plasma para subir la pared). Las marcas están en `BACKLOG.md` (O-51). En VQ3 el bot no sube la pared de `rpcombo`: tras el cohete, el lanzador tarda en dejar sacar el plasma y para entonces ya cae. Todas tienen la vista en solitario (O-39): no ves a los demás ni sus cohetes, plasma o granadas.

- **`rjlong`, salto largo con cohete.** Quieto en la bandera; un cohete desde el suelo o justo después de saltar (400 ms), dentro del círculo de salida (64 u), detrás de la línea y a menos de 5 m/s (no vale coger carrera). Cuenta la distancia desde la línea, en su dirección, hasta donde caes; hay que caer dentro del campo (16 m de ancho, 64 m de largo, una raya cada 5 m) y a la misma altura. Faltas: segundo cohete, disparar fuera del círculo, pasado de la línea o corriendo, pisar la línea antes de despegar, caer fuera o antes de la línea, que el cohete no te empuje, más de 8 s en el aire. Técnica: mirando al campo, mira hacia abajo, salta y dispara al suelo justo detrás de los pies. Salud 100, sin armadura.
- **`rjdouble`, doble cohete en altura.** Quieto en la bandera, a 3 m de una pared de 48 m con una banda cada 2 m. Primer cohete desde el suelo (o 400 ms después de saltar), el segundo en el aire. Cuenta el punto más alto sobre el despegue; el intento acaba al tocar el suelo. Faltas: segundo cohete desde el suelo, tercer cohete, aterrizar sin haber disparado el segundo. Técnica: salta con el primero pegado a la pared; cerca de lo más alto, dispara el segundo a la pared a la altura de los pies. Salud 100, armadura 100.
- **`pcheight`, escalada con plasma, altura.** Quieto en la bandera, a 3 m de una pared lisa de 64 m con escala. Los 5 segundos empiezan con el primer disparo o el primer salto; cuenta el punto más alto sobre el suelo en esos 5 s. Tocar el suelo acaba el intento. Técnica: de cara a la pared, salta y dispara a la pared justo por debajo de los pies manteniendo adelante. Salud 100, armadura 200.
- **`pctime`, escalada con plasma, tiempo.** Pared de 24 m (con escala). El reloj empieza al moverte, saltar o disparar desde la bandera y para al estar de pie arriba. Volver al suelo después de haber subido es falta; límite 2 minutos. Salud 100, armadura 200.
- **`pcledges`, escalada con plasma, repisas (O-43).** Una pared de 16 m de ancho con seis pisos que salen 6 m de la cara, uno cada 5 m (a 5, 10, 15, 20, 25 y 30 m; el último está a ras de lo alto de la pared). Cada piso tiene un agujero de 4 × 4 m pegado a la pared: en los pisos impares está 3 m al oeste del centro y en los pares 3 m al este, así que el camino zigzaguea. Se trepa la cara con el plasma, se pasa por el agujero, se sale al piso y se va (andando, o deslizándose de lado mientras se trepa) hasta debajo del siguiente agujero, 6 m más allá. Entre pisos quedan 4 m libres. Los lados, la espalda y el frente de los pisos (desde el primero hacia arriba) tienen *playerclip*: el plasma lo atraviesa, los jugadores no, así que solo se sube por los agujeros. La bandera está 2 m delante de los pisos. Mismo reloj y faltas que `pctime`: llegar de pie arriba para el reloj; volver al suelo es falta, caer a un piso de abajo no. Técnica: mirando a la pared, salta y dispara a la pared junto a los pies; arriba, deja de disparar y sal del agujero hacia el lado del siguiente (en el aire, CPM solo con el lateral se mueve muy despacio: gira hacia ese lado y pulsa adelante). Funciona en las dos físicas: cada tramo es de 5 m y en VQ3 una escalada desde parado llega a unos 14 m.
- **`gjlong`, salto largo con granada.** Como el salto de longitud: carrera de 20 m desde la pared (con los saltos que quieras), el salto que pasa la línea es el que se mide y pisar en la línea o más allá antes es falta. Ese salto tiene que llevar el empujón de una granada (al despegar o en el aire); sin él, falta. Cae en el campo (16 × 64 m) y a la misma altura. Técnica: lanza una granada a tus pies por delante, corre hacia ella y salta cuando explota. Salud 100, armadura 100, granadas sin límite.
- **`gjplatform`, plataformas con granada.** Desde la bandera, subir con saltos de granada a una plataforma de 8 m y desde ella a la de 16 m (un salto de granada da unos 13 m como mucho: hacen falta los dos). El reloj empieza al moverte, saltar o disparar y para de pie arriba. Volver al suelo es falta. Salud 100, armadura 150.
- **`rpcombo`, cohete y plasma.** Pasillo cerrado: cajón de salida de 3 m, 23 m de carrera, una franja rayada de 16 m que no se puede tocar (se cruza con un salto con cohete) y 12 m hasta una pared de 20 m; la meta es una línea 2 m dentro de su parte de arriba. Tocar la franja es falta; volver detrás de la salida anula el intento; límite 1 minuto. Cohetes y plasma sin límite, salud 100, armadura 200.
- **`rjtunnel`, túnel con cohetes.** Pasillo de 128 m, 8 m de ancho y 8 m de alto (techo de *playerclip*: la luz entra), con una raya cada 32 m. Cajón de salida de 3 m; el reloj empieza en la línea de salida y para en la de llegada. La marca es la velocidad media: 128 m entre el tiempo. 5 cohetes por intento. Volver detrás de la salida anula el intento; límite 1 minuto. Técnica: salta y dispara al suelo detrás de ti; entre cohete y cohete, strafe jump. Salud 100, armadura 150.

### Pruebas combinadas y por equipos (O-33)

**Equipos.** El modo sigue siendo race, todos contra todos: no se usan los equipos rojo y azul del motor. Los equipos los hace el juego al empezar cada ronda de una prueba por equipos (en la intro, y otra vez al "GO" si alguien ha entrado o salido entretanto), con quien esté jugando:

- Con 2 o 3 jugadores, un solo equipo que juega contra el reloj (sin medallas). Con 4 o más, ceil(n/4) equipos (al menos 2), de 2 a 4 jugadores y como mucho uno de diferencia entre ellos (4: 2+2, 5: 3+2, 9: 3+3+3).
- Equilibrados por la marca personal de cada uno en el recorrido de la prueba (relevos: la contrarreloj de 100 m; contrarreloj por equipos: la curva de bunny hop): primero los que tienen PB, del mejor al peor, luego los que no (y los bots) al azar, repartidos en serpiente (1, 2, ..., k, k, ..., 1).
- Se anuncian en el chat (`Teams: 1: Ann, Bob | 2: Cid, Dan`), con un aviso en el centro a cada uno y en una segunda línea del HUD, debajo de la de la prueba (`Team 2: Cid, Dan`).
- Un jugador solo no puede jugarlas: con menos de 2 jugadores se saltan en la rotación (`oly_event` las arranca igual, pero nadie tiene equipo y la ronda acaba por tiempo). Quien entra durante la competición espera a la siguiente ronda.
- Formato libre: cada equipo hace tantos intentos como quiera y cuenta el mejor. La marca del equipo es la de cada uno de sus jugadores en la clasificación (sale con `team N`). **Medallas por equipo:** todos los del primer, segundo y tercer equipo (si hay al menos 2 equipos con alguna persona). **Sin récords ni PB:** los equipos cambian cada ronda, así que un récord de un equipo concreto casi nunca se volvería a disputar.

| Prueba (`oly_event`) | Qué hay que hacer | Cómo se mide | Faltas |
|---|---|---|---|
| `relay`: relevos | En la recta de 100 m de la contrarreloj. Todo el equipo espera quieto en el cajón de salida. El primero corre de la salida a la meta; al cruzarla, el siguiente recibe "GO!" y sale desde el cajón; y así hasta el último. Hay tantas postas como jugadores tiene el equipo más grande: en un equipo más pequeño, el primero vuelve a correr (vuelve solo al cajón al acabar su posta). | segundos, de la salida del primero a la llegada del último (incluye lo que se tarda en salir en cada relevo) | salir antes de tu relevo (salida falsa, también si sale otro del equipo al que aún le toca correr), volver detrás de la salida, más de 3 minutos: el intento del equipo no vale |
| `teamtrial`: contrarreloj por equipos | En la curva de bunny hop (la S del parque). Todo el equipo quieto en el cajón; el reloj del equipo empieza cuando cruza la salida el primero, y los demás tienen 10 s para salir. Cada uno hace el recorrido pasando sus puertas. | segundos hasta que llega el último del equipo (si los equipos son de distinto tamaño, el que hace el número del equipo más pequeño: uno más grande puede perder al más lento) | quien se salta una puerta, vuelve detrás de la salida o sale tarde queda fuera de ese intento; si ya no pueden llegar suficientes, el intento no vale; más de 3 minutos |

Después de cada intento (con marca o sin ella) el equipo vuelve al cajón. Los bots juegan las dos: esperan quietos en el cajón y salen cuando les toca, hacia la siguiente puerta y la meta.

**`pentathlon`: pentatlón.** Cinco pruebas seguidas, cada una una ronda normal (intro, práctica, competición y podio; sus marcas, PB, récords y medallas cuentan para esa prueba como siempre): `longjump`, `hurdles`, `circlejump`, `flickrail` y `rjlong`. El título dice la posta (`Pentathlon 2/5: 100 m hurdles`). La mejor marca de cada uno en cada prueba da puntos con una tabla al estilo del decatlón, P = 1000 · (d / |R − B|)^C, con d lo que la marca mejora a B (sin marca o peor que B: 0 puntos):

| Prueba | B (0 puntos) | R (1000 puntos) | C |
|---|---|---|---|
| salto de longitud | 2,00 m | 8,00 m | 1,5 |
| 100 m vallas | 16,000 s | 8,000 s | 1,75 |
| circle jump | 3,00 m | 9,00 m | 1,5 |
| flick rail | 40,00 s | 10,00 s | 1,25 |
| salto largo con cohete | 2,00 m | 14,00 m | 1,25 |

Después de cada prueba el chat da la clasificación. Tras el podio de la quinta viene el del pentatlón: la marca es la suma de los puntos, con medallas, PB y récord como cualquier marca individual. Quien llega tarde suma 0 en las que se perdió. Cambiar de prueba con `oly_event` o de mapa a mitad lo cancela (sin marca de pentatlón). En `oly_playlist` cuenta como una entrada. Los bots juegan las cinco (desde O-51 también el salto con cohete).

---

## 4. El estadio (`oly_stadium`)

1 metro = 32 unidades del juego.

![Plano de las dos plantas](img/plan.png)

**Planta baja (cielo abierto)**

El estadio es un óvalo en el centro de una explanada de césped. Los muros exteriores y el techo del mapa son cielo, así que no se ven.

- **Pista:** óvalo con rectas de 144 m y 8 calles rojas con líneas blancas.
- **Recta sur:** los 100 m lisos van por las calles 1 a 4 y los 100 m vallas por las 5 a 8. La salida y la meta son líneas blancas que cruzan la pista. Hay 10 vallas por calle, de postes y travesaño de 32 u: más altas que un escalón, así que hay que saltarlas.
- **Centro** (272 × 128 m, césped):
  - **Vestíbulo** (oeste): puntos de aparición, sombrillas y la rampa al sótano.
  - **Salto con jump pad:** pista, jump pad verde al nivel de la pista y un foso de arena de unos 165 m.
  - **Salto de longitud:** pista roja, tabla de batida blanca y foso de arena.
  - **Strafe jump:** calle roja con la salida y la puerta marcadas en blanco.
  - **Salto de altura con cohete** (este): zona de hormigón con una torre de escala, una banda cada 2 m hasta 48 m.
- **Gradas** en todo el contorno:
  - 16 filas de asientos azules, con una fila blanca cada cinco.
  - Un pasillo arriba y una fachada blanca con pilastras.
  - Una cubierta de toldos inclinados sobre mástiles con tirantes.
  - Fuera, cuatro torres de focos.
- **Vuelta deslizante** (O-44) alrededor del estadio, por fuera: pista de suelo deslizante de 20 m con calles, chevrones, curvas peraltadas, muros y *playerclip* (ver la sección 3).
- **Túnel de armas** (O-45) debajo de ella, bajo tierra: 20 m de ancho y 16 m de alto, cuatro escalones de 4 m (ver la sección 3).

**Parque olímpico** (al norte del estadio, O-28)

Una explanada de césped con una parcela por familia de pruebas nuevas, de oeste a este: tiro (O-32), torre y campo de cohetes (O-31), saltos (O-30), circuito (O-29) y pista de hielo (O-29). Cada parcela mide 94 × 248 m, tiene un borde blanco y, en su extremo sur, el punto de llegada y un pad de vuelta al vestíbulo. Un paseo pavimentado une los extremos sur de las parcelas.

- **Cómo se llega:** en el vestíbulo, al oeste de los puntos de aparición, hay cinco pads de colores (rojo tiro, naranja torre, amarillo saltos, verde circuito, azul claro hielo). Cada uno lleva a su parcela; el pad del mismo color en la parcela devuelve al vestíbulo. Cuando empieza una prueba con sede en el parque, los jugadores aparecen directamente en ella (en su salida o en los puntos de aparición de su estación).
- **Circuito** (O-29), de oeste a este: la curva de bunny hop (una S de tres calles rojas de 12 m entre dos medianas azules de 4 m de alto; curvas de 472 u de radio exterior), el slalom (calle de 16 m, 10 postes a rayas cada 12 m con la línea blanca del lado por donde se pasan) y los obstáculos (foso de arena con una plataforma a 120 u: escalones de 40 u, huecos, viga de 16 u, túnel de 48 u de alto, meta y rampa de bajada). Las tres salidas, en el extremo sur, con su cajón.
- **Pista de hielo:** 78 × 216 m de hielo resbaladizo (shader `textures/oly/ice` con `surfaceparm slick`) con vallas bajas y una entrada al sur. Al oeste, la calle de los 100 m en hielo (16 m de ancho, alfombra de salida de hormigón y 108 m de hielo para frenar después de la meta), separada por una valla alta del circuito de hielo: tres calles de 14 m entre dos islas de 7 m, con dos horquillas cerradas por vallas.
- **200 m** (O-29): en la pista del estadio. La salida está en la curva este (cajón con su pared, línea blanca) y la meta en la recta norte, en x -1600, frente a la salida de los 100 m.
- **Campo de tiro** (O-32, parcela oeste): la calle del tiro largo (oeste, con una línea cada 16 m y un parapeto blanco al fondo), la calle roja de *run and rail* (200 m, con su cajón de salida y seis vitrinas de cristal azulado alrededor de otros tantos blancos), un paseo hacia el norte, y en la columna este los puestos uno tras otro: flick rail (una bahía con paredes en tres lados), seguimiento con LG (otra bahía), blanco móvil (campo pavimentado con parapeto), skeet (dos casetas) y blanco volante (cielo abierto).
- **Saltos** (O-30, parcela del medio): de oeste a este, la pista del salto en rampa (rampa de hormigón y foso de arena con una línea cada metro), la del circle jump (un cajón rojo corto, la línea blanca y su foso), y la de las camas elásticas (5 jump pads sobre la hierba y una diana de 10 anillos al final). Al norte del circle jump, la torre de la caída controlada: 9 columnas blancas, cada una más baja y más pequeña, con la plataforma amarilla.
- **Torre y campo de cohetes** (O-31, `venues/tower.py`): todo mira al norte. Al oeste, la pista y el campo del salto con granada, la pared de 24 m de `pctime` y la de 30 m con seis pisos agujereados de `pcledges`; en el centro, el campo del salto largo con cohete, la pared de 48 m de `rjdouble`, la de 64 m de `pcheight` y las dos plataformas de `gjplatform`; al este, el pasillo de `rpcombo` y el túnel de 128 m de `rjtunnel`. Las paredes llevan una escala de bandas cada 2 m.
- **Bobsleigh** (O-57, `venues/bobsleigh.py`, segunda fila, columnas 3 y 4): la torre de salida al noroeste, el canal de hielo en zigzag hacia el sur y la meta al suroeste, a ras de suelo. Se llega por el pad turquesa del vestíbulo.
- Las demás parcelas están reservadas: cada familia construye su sede en su propio módulo del generador.

**Sótano**
- **Pasillo** que lo recorre de lado a lado. Se baja por la rampa del vestíbulo.
- **Sala de hielo**: plataforma central fija y 3 anillos que se hunden en la lava durante la eliminación. Un jump pad sube desde la orilla.
- **10 calles de plataformas**: cada una empieza en una repisa a la que se sube por dos escalones.
- **Sala de puntería**: reservada para futuras pruebas.

| | |
|---|---|
| ![Desde la grada sur](img/02-from-stands.jpg) | ![Salida de los 100 m y vallas](img/04-sprint-start.jpg) |
| ![Curva con las calles](img/09-track-curve.jpg) | ![Bajo la cubierta](img/05-roof.jpg) |
| ![Pistas de salto](img/06-jumps.jpg) | ![Escala del cohete](img/07-rjscale.jpg) |
| ![Vestíbulo](img/03-lobby.jpg) | ![Por fuera](img/08-outside.jpg) |
| ![Plataforma de hielo](img/15-icefall.jpg) | ![Plataformas, nivel blanco](img/12-platforms-white.jpg) |

---

## 5. Comandos

**Para cualquier jugador**

| Comando | Qué hace |
|---|---|
| `oly_top [prueba]` | Récords del servidor (de la prueba actual o de la indicada). |
| `oly_pb [prueba]` | Tus mejores marcas personales. |
| `oly_rules [prueba]` | Las reglas completas (y la técnica, si la prueba la explica) en tu chat. |
| `oly_reset` | Te devuelve a la salida. No funciona durante tandas ni eliminación. |
| `oly_stations` | Lista las estaciones de pruebas del mapa. |
| `oly_help` | Lista los comandos de las Olimpiadas. |
| `oly_login <clave>` | Te hace administrador hasta que te vayas, si la clave es `oly_adminPassword` (O-47). Tras una clave mala hay que esperar 2 s. |

**Consola del servidor** (o tu consola, si juegas en local)

| Comando | Qué hace |
|---|---|
| `oly_event <prueba>` | Salta a esa prueba ya. La ronda en curso termina sin medallas. |
| `oly_next` | Termina la fase actual (intro, práctica, competición o podio) y pasa a la siguiente. Funciona sin jugadores: la ronda llega al podio y, si no hay nadie para la siguiente prueba, se queda parada. En una ronda parada, empieza la siguiente prueba de la lista. |
| `oly_status` | Fase, prueba, clave de récords, tiempo restante y número de marcas; con la vista en solitario (O-39), `view solo` y cuántos jugadores están ocultos. En otra línea, lo que tienen los clientes (`olympics: oly_cur "<configstring>" at <hora del servidor>`, con el final de la fase, O-40). |
| `oly_board` | La clasificación que recibe un cliente al pulsar TAB, tal como se manda (`olympics: board "..."`, O-40). |
| `oly_save` | Guarda las estaciones del mapa. |
| `oly_botcmd <n> <comando>` | El bot con número de cliente `n` ejecuta el comando como si lo escribiera un jugador (lo usa `smoke.sh` para probar O-47). |
| `oly_review …` | Revisar marcas señaladas (O-53): ver [Juego limpio](#juego-limpio-o-53). También para administradores desde su consola. |

**Administradores** (jugador local, privilegios ≥ 2 en `access.txt`, o quien hizo `oly_login`), desde su consola

| Comando | Qué hace |
|---|---|
| `oly_event [prueba]` | Como en la consola del servidor. Sin prueba, lista las del mapa. |
| `oly_next` | Como en la consola del servidor. |
| `oly_place <prueba> start` | Pone la salida donde estás, mirando hacia donde miras. |
| `oly_place <prueba> <línea\|puerta\|meta>` | Pone el segundo punto de la estación. |
| `oly_place <prueba> width <u>` | Medio ancho de la línea (de 16 a 2048). |
| `oly_remove <prueba>` | Quita la estación. |
| `oly_save` | La guarda en `olympics/maps/<mapa>.json`. |

En `oly_stadium` todas las estaciones vienen ya en el pk3. Solo hay que colocarlas a mano en otros mapas.

### Comandos de chat (O-50)

Cualquier jugador puede escribirlos en el chat (`say` o `say_team`). Al entrar en el servidor, el mensaje de bienvenida recuerda que `!h` muestra la ayuda. La respuesta solo la ve quien pregunta; el comando no sale en el chat de los demás. Una palabra con `!` que no es un comando (`!gg`) se queda en el chat normal.

| Comando | Qué hace |
|---|---|
| `!h` o `!help` `[página]` | La ayuda: los comandos (página 1) y cómo van las votaciones (página 2). |
| `!events [página]` | Las pruebas que se pueden jugar en este mapa. Las que `oly_voteEvents` no deja votar llevan `(no vote)`. |
| `!rules [prueba]` | Las reglas completas de la prueba actual o de la indicada. |
| `!vote <prueba>` | Pide jugar esa prueba. Si se vota durante la intro o la práctica (todavía no cuenta ninguna marca), la prueba empieza en cuanto se aprueba; si no, será la de la próxima ronda. |
| `!vote next` | Pide saltarse la prueba actual. Solo durante su intro o su práctica, y nunca a mitad de una prueba combinada. |
| `!vote` | Cómo va la votación en curso, o qué prueba quedó votada para la próxima ronda. |
| `!yes`, `!no` | Votar sí o no. Se puede cambiar el voto mientras siga abierta. |
| `!veto` | Solo administradores: cancela la votación en curso y la prueba que haya quedado votada. |
| `!top [prueba]` | Los 10 mejores del servidor en la prueba actual o en la indicada (con las reglas y la estación de este mapa). |
| `!records [página]` | El récord del servidor de cada prueba de este mapa. |
| `!pb [prueba\|página]` | Tus mejores marcas en las pruebas de este mapa, o en la indicada. |
| `!medals` | El medallero del servidor: los 10 jugadores con más medallas (oro, luego plata, luego bronce; SteamID verificado). |
| `!stats` | Tus medallas, cuántas marcas personales tienes guardadas, los intentos que suman y cuántos récords del servidor tienes en este mapa. |

**Votaciones.** Cuentan todas las personas conectadas, jueguen o miren (los espectadores juegan la próxima ronda); los bots ni votan ni cuentan. Quien la propone vota sí. Se aprueba en cuanto votan sí más de la mitad, se rechaza en cuanto ya no puede llegar a la mitad, y si en 20 s no se ha decidido, se rechaza. Solo hay una votación a la vez, 30 s de espera tras cada una y 60 s entre dos votaciones de la misma persona. No se vota durante el intermedio. Una votación solo elige la prueba de una ronda: no toca marcas, récords, medallas, cvars ni el mapa, ni puede echar a nadie, y nunca corta una competición en marcha (si se aprueba durante la competición o el podio, la prueba queda para la ronda siguiente). `oly_event` de un administrador va por delante de la prueba votada, que se juega después. `oly_allowVote 0` desactiva las votaciones y `oly_voteEvents` limita qué pruebas se pueden votar.

**Seguridad.** El chat se trata como entrada hostil. Un comando es `!` más una palabra de la tabla fija de arriba (sin distinguir mayúsculas); su argumento solo puede ser el nombre exacto de una prueba de la tabla de pruebas, `next` o un número de página del 1 al 20. Si la línea lleva cualquier otra cosa (códigos de color, comillas, `;`, `%`, saltos de línea, caracteres no ASCII, más de 48 caracteres, un segundo argumento, el nombre de un jugador…), se rechaza entera y no hace nada. Las respuestas y el log solo usan los nombres de la tabla, nunca el texto escrito, y nada del chat llega a la consola del servidor. Cada jugador puede lanzar 3 comandos seguidos y luego uno cada 2 s; cada respuesta es un único mensaje de tamaño acotado (las listas largas van por páginas), así que no llenan el búfer de comandos fiables del cliente. En el log: `OlyChat: <cliente> <comando> [argumento]`, `OlyChat: … refused, bad arguments` / `too fast`, y `OlyVote: …` para cada votación (quién la llama, votos, resultado).

---

## 6. Cvars

| Cvar | Por defecto | Para qué |
|---|---|---|
| `oly_enable` | 0 | Activa el modo. Se aplica al cargar el mapa y requiere race. |
| `oly_playlist` | `all` | Las pruebas que entran en la rotación. Cada palabra es una prueba (`longjump`), una familia (`jump`, `movement`, `course`, `arena`, `rocket`, `plasma`, `grenade`, `aim`, `combined`, `team`: todas sus pruebas) o `all` (todas). Una prueba repetida se juega una vez. La rotación se salta las de equipo sin jugadores suficientes y `pctime` con física VQ3 (en VQ3 el plasma no vence a la gravedad); `oly_event` las arranca igual. |
| `oly_rotation` | `category` | `category` alterna tipos de prueba (salto, movimiento, carrera…). Cualquier otro valor sigue el orden de la lista. |
| `oly_introTime` | 15 | Segundos de intro. |
| `oly_practiceTime` | 30 | Segundos de práctica (0 la desactiva). |
| `oly_roundTime` | 120 | Segundos de competición, salvo en las pruebas que fijan los suyos. |
| `oly_podiumTime` | 10 | Segundos de podio. |
| `oly_minMedalPlayers` | 2 | Jugadores mínimos para repartir medallas. |
| `oly_requireSteamAuth` | 1 | 1: solo se guardan las marcas con SteamID verificado. 0: las demás se guardan aparte, como no verificadas. |
| `oly_strafeTime` | 5 | Segundos de la prueba `strafe`. |
| `oly_runUp` | 256 | Carrerilla máxima del salto de longitud en mapas sin estación. |
| `oly_adminPassword` | (vacía) | Clave de `oly_login` para hacerse administrador de las Olimpiadas (O-47). Vacía: nadie puede usar `oly_login`. No se guarda en la configuración. |
| `oly_botPilot` | 1 | Los bots juegan todas las pruebas (O-51; el salto de longitud también sin estación) con las mismas reglas que los jugadores. 0: se quedan quietos. |
| `oly_targetSeed` | 0 | Semilla de la forma de los blancos móviles (O-49). 0: una nueva en cada ronda (y otra para la práctica). Otro valor: la misma en todas las rondas, para repetir una ronda o probar. |
| `oly_botError` | 1 | Escala del error de batida de los bots, mayor cuanto menor es su nivel: en el salto de longitud un bot de nivel 1 bate hasta 2 m antes de la línea (nunca después, así que no hace nulos) y uno de nivel 5 hasta 0,4 m. En las vallas el error va hacia los dos lados, pero siempre deja pasar la valla. 0: todos los bots baten perfecto. |
| `oly_physics` | `cpm` | Física de todas las pruebas: `vq3` (Quake 3 vanilla) o `cpm` (CPM hasta donde llega la física PQL de Quake Live). Se aplica al cargar el mapa: pone los `pmove_*` y el cohete, el plasma y la granada del preset y los devuelve a su valor al cambiar de mapa. Sale en el serverinfo, en el HUD, en el banner de la intro y en el menú de unirse. Detalles en `docs/olympics/BACKLOG.md` (O-26). |
| `oly_allowVote` | 1 | Votaciones de prueba en el chat (`!vote`, O-50). 0: desactivadas; los demás comandos de chat siguen funcionando. |
| `oly_voteEvents` | `all` | Las pruebas que se pueden votar: `all` o nombres de prueba separados por espacios (`longjump sprint slidelap`). |
| `oly_ghost` | 1 | El fantasma de la prueba (O-52): 0, nunca; 1, en la intro y la práctica; 2, también en la competición, como liebre. Ver [Fantasma](#fantasma-o-52). |
| `oly_runLogs` | 1 | Guarda el registro de entradas de cada marca que entra en el top 10 o queda señalada, y el servidor lo reproduce para comprobarla (O-53). 0: ni registros ni reproducción. |
| `oly_testMarks` | 0 | Solo para pruebas (`smoke.sh`): las marcas de los bots se guardan (en el almacén `guid`), con trucos o sin ellos. Nunca en un servidor de verdad. |
| `oly_testFlag` | (vacía) | Solo para pruebas: toda marca que se guarde lleva esta señal (`test`, o cualquier nombre de la lista de señales). |
| `oly_landMarkTime` | 8 | Segundos que la bandera roja marca dónde cayó un salto de longitud (0: sin bandera). El siguiente intento del mismo jugador la quita antes. |

Con `sv_cheats 1` no se guarda ninguna marca.

Del cliente (O-48): `cg_olyAnnouncer` (1: el locutor habla; 0: calla) y `cg_olyAnnouncerLang` (`en` por defecto, o `es`), ver [Locutor](#locutor-o-48).

---

## 7. Récords y marcas personales

- **Dónde se guardan:** cada jugador tiene un fichero `olympics/players/<steamid>.json` con sus mejores marcas, intentos y medallas. Las marcas no verificadas van a `olympics/unverified/players/`.
- **Qué marcas se comparan:** cada marca se guarda bajo una clave con la prueba, el mapa (o la estación), la física (`vq3` o `cpm`) y una huella de las reglas, por ejemplo `longjump@*#r3-cpm-1a2b3c4d`. Así solo se comparan marcas hechas en las mismas condiciones: una marca CPM nunca bate un récord VQ3. Si cambia la física del servidor (gravedad, velocidad…), la huella cambia y las marcas empiezan de cero.
- **Marcas de antes de O-26:** no llevaban la física en la clave. Se hicieron con la factory `race` de Quake Live, que es PQL, así que al arrancar un servidor `cpm` pasan a la clave `cpm` (se reescribe el fichero; el `.bak` guarda la copia). Un servidor `vq3` las deja como están.
- **Bots:** aparecen en la clasificación de la ronda, pero nunca se guardan sus marcas (ni récords ni marcas personales; salvo con `oly_testMarks 1`, solo para pruebas) y no ganan medallas: las medallas son para los tres primeros jugadores humanos, y para el mínimo de `oly_minMedalPlayers` solo cuentan humanos. Su mejor carrera de cada prueba sí se guarda, aparte, como demostración del [fantasma](#fantasma-o-52).
- **Pruebas sin récords:** las de eliminación, como `icefall`, no guardan récords porque la marca depende de los rivales. Las medallas sí se guardan.

### Juego limpio (O-53)

**La física es la misma para todos.** Antes, el servidor movía a cada jugador en trozos del tamaño de lo que tardaba su cliente entre comando y comando: a 60, 125, 250 o 333 fps el mismo salto salía un poco distinto. Ahora, en las Olimpiadas, el movimiento va en pasos fijos de 8 ms (`pmove_fixed 1`, `pmove_msec 8`, puestos por los dos presets de física) en el servidor y en la predicción del cliente, que los recibe con el resto de la física. Con la misma entrada, la trayectoria es idéntica a cualquier fps; lo único que cambia es la resolución con la que un cliente lento puede mover el ratón (a 60 fps manda una orden cada 16–17 ms). `tests/olympics_fixedstep_regression.c` lo mide (ver BACKLOG, O-53). La vista se dibuja donde corresponde al instante actual, así que va suave a cualquier fps.

Como esto cambia las marcas, la huella de reglas de todas las claves cambia (lleva `pmove_fixed` y `pmove_msec`): las marcas anteriores no se mezclan con las nuevas.

**Tres almacenes, siempre separados:**

- `verified`: SteamID comprobado por Steam. Son las únicas que el servidor anuncia como «récord del servidor» cuando hay alguna; una marca no verificada que no supera el récord verificado se anuncia solo como mejor marca no verificada.
- `unverified`: SteamID sin comprobar (`oly_requireSteamAuth 0`). En las tablas sale como «(unverified)».
- `guid`: jugadores sin SteamID, por su `cl_guid`, que cualquiera puede falsear. En las tablas sale como «no Steam id»; nunca da récords, solo marcas personales.

**Marcas señaladas, nunca rechazadas.** El juego no tira ni prohíbe ninguna marca: los jugadores son creativos y un truco de física válido cuenta. Cuando una marca parece rara se guarda y se clasifica igual, pero con **señales** que piden que un administrador la mire, y las tablas la muestran como **«(under review)»** (`oly_top`, la clasificación con TAB, el banner de la intro); el anuncio dice «New server record (pending review)!». Las señales:

| Señal | Cuándo |
|---|---|
| `speed_over_band` | La velocidad horizontal pasó del máximo verosímil de la prueba (distinto en VQ3 y CPM). |
| `height_over_band` | Subió más sobre el punto de salida de lo que la prueba permite (saltos en llano). |
| `score_over_band` | Una marca (más es mejor) por encima del máximo verosímil. |
| `time_below_floor` | Un tiempo por debajo del mínimo: el de la tabla, o lo que tarda en recorrer en línea recta la estación a la velocidad máxima de la prueba. |
| `teleport_jump` | Se movió en un paso más de lo que su velocidad permite, o el servidor lo movió lejos sin teletransporte. |
| `lag_burst` | Durante el intento: un hueco de más de 250 ms entre órdenes, más de 250 ms de órdenes en un solo frame del servidor (lag, pérdida de paquetes), o una hora de orden fuera de lo que el servidor acepta. |
| `cheats_cvar` | `noclip`, `god` o `notarget` durante el intento, o `timescale` distinto de 1. |
| `resim_mismatch` | El servidor reprodujo el registro de entradas y no salió la misma carrera. |
| `test` | Puesta por `oly_testFlag` (solo pruebas). |

Las marcas de `unverified` y `guid` llevan además `unverified` o `guid`, que dicen quién la hizo pero no la ponen en revisión. Los umbrales son datos, una tabla por prueba en `code/game/g_olympics_fair.h` (`olyFairRules`), muy por encima de lo que logran los bots y la simulación: se ajustan ahí.

**Revisión.** Los administradores (o la consola del servidor) usan `oly_review`:

| Comando | Qué hace |
|---|---|
| `oly_review list [prueba] [almacén]` | Las marcas en revisión de las tablas de este mapa (con prueba: toda su tabla). |
| `oly_review ok <prueba> <puesto> [almacén]` | Quita las señales de revisión a la marca de ese puesto (1–10). |
| `oly_review reject <prueba> <puesto> [almacén]` | Aparta la marca: sale de la tabla y pasa a la lista `rejected` del fichero del jugador. No se borra. |
| `oly_review rejected [prueba] [almacén]` | Las marcas apartadas, numeradas. |
| `oly_review restore <prueba> <n> [almacén]` | Devuelve la marca apartada número `n` (si el jugador no tiene ya una mejor). |

`almacén` es `verified`, `unverified` o `guid`; sin él, `ok`/`reject`/`restore` usan el de este servidor (`verified` con `oly_requireSteamAuth 1`, si no `unverified`) y `list`/`rejected` miran los tres. Solo se aceptan nombres de prueba de la tabla, números pequeños y esas tres palabras; cualquier otra cosa se rechaza. Todo queda en el log como `OlyReview: …`.

**Registros de cada carrera.** Cuando una marca nueva entra en el top 10 (o queda señalada), el servidor guarda lo que hizo el jugador en esa carrera: el estado de salida y cada orden (hora, ángulos, botones, movimiento, arma), lo que el servidor cambió entre medias (empujones, teletransportes) y puntos de control de la posición. Va en `olympics/runs/<almacén>/<clave>/<id>.run`, binario, con versión y suma de comprobación, de 64 KB como mucho (unos 60 s de carrera; si es más larga se guarda el principio). En las pruebas de movimiento puro (`olyFairRules` con `resim`) el servidor **reproduce** el registro en este mapa con la misma física, en segundo plano, y comprueba que sale la misma carrera; si no, añade `resim_mismatch` (nunca la quita). En el log: `OlyReview: resim ok …` o `OlyReview: resim mismatch …`.

---

## 8. Estado y problemas conocidos

El mapa es un **prototipo**: está generado por script y todavía no se ha probado con varios jugadores.

- **HUD del race:** los mensajes del race que no pintan nada aquí ("The match will begin when more players join", "Press MOUSE3 to respawn", la caja "LAST TIME") ya no salen (O-02); en el sitio de la caja va la cuenta atrás de la fase (O-40). Un cliente de antes de esos cambios los sigue mostrando.
- **Pista:** el rojo de las calles sale demasiado oscuro, casi granate.
- **Gradas:** quedan en sombra bajo la cubierta y se ven oscuras.
- **Borde del mapa:** desde fuera del estadio, el césped se corta de golpe donde empiezan los muros de cielo.
- **Bots:** juegan todas las pruebas (`oly_botPilot`; O-51): cada prueba tiene su piloto, con las mismas reglas que los jugadores, y el juego da la prueba por mala (`bad event`) si le falta. Buscan una marca decente, no la mejor: sus marcas, con VQ3 y con CPM, están en `BACKLOG.md` (O-51). Nunca se guardan ni ganan medallas. La única que no completan es `rpcombo` en VQ3 (ver arriba).
  - **Strafe, salto con strafe y salto alto con cohete (O-51):** en `strafe` el bot busca la dirección con más sitio llano y encadena saltos con *strafe* por ella (gira 60° al acercarse a un muro): unos 29–30 m/s. En `strafejump` hace lo mismo por el centro de la calle desde la bandera: unos 32,5 m/s. En `rjhigh`, quieto bajo el cielo abierto, salta y dispara el cohete a sus pies: unos 8,6 m en VQ3 y 9,6 m en CPM.
  - **Plataforma de hielo (O-51):** el suelo es de hielo, así que el bot pide moverse hacia la diferencia entre la velocidad que lleva y la que quiere. Se queda en el centro (los anillos se hunden desde fuera) y va a por el rival más cercano que no esté más al centro que él, de cara y con el guante.
  - **Vallas:** el bot busca la valla que tiene delante (un trazado con su caja, por encima de la altura de escalón) y salta para estar en lo alto del salto justo encima. No necesita saber dónde están las vallas en el mapa.
  - **Salto con jump pad:** corre hasta el pad sin saltar; el pad hace el resto. No hace *air strafe*, así que su marca es siempre la misma (unos 56 m en el estadio).
  - **Salto de longitud sin estación:** el bot busca a su alrededor una dirección llana y sin obstáculos con sitio para la carrera y el salto, toma tanta carrerilla como quepa (como mucho `oly_runUp`) y salta antes de pasarse. Aquí la marca va de la batida a la caída, así que batir antes apenas la cambia: los bots hacen casi siempre la misma (unos 7,2 m).
- **Pruebas con armas (O-31):** no se han jugado a mano todavía; las alturas, distancias, salud y armadura están elegidas sobre el papel. El plasma y la granada van en los presets de `oly_physics` y en la huella de las reglas (O-35). En VQ3 (empuje propio del plasma 1, radio 20) cada bola empuja unos 72 u/s hacia arriba, 10 por segundo, menos que la gravedad (800): la escalada frena la caída pero no sube sin fin. Con puntería perfecta, desde un salto se llega a unos 13 m, así que `pctime` (24 m) no se puede subir en VQ3 y `pcheight` da alturas mucho menores; `rpcombo` (con un salto de cohete) quizá, pero su bot no lo consigue (O-51). `pcledges` (O-43) se sube en las dos: cada tramo es de 5 m desde un piso, y su bot llega arriba en VQ3 (unos 11 s) y en CPM (unos 10 s). Falta probarlo a mano. Los bots juegan todas (O-51); en CPM el bot de `pcheight` sube más de 64 m en los 5 s de la escalada.
- **Instalación de prueba en Titan:** el `pak01.pk3` es el de la nightly, mientras que el ejecutable y los módulos se compilaron con el código de las Olimpiadas.

Los pantallazos se hicieron con `r_vertexLight 0`, `r_picmip 0` y `r_fastsky 0`. Con un preset competitivo (vertex light, picmip alto) el mapa se ve casi negro.

---

## 9. Para desarrolladores

### Código

| Fichero | Contenido |
|---|---|
| `code/game/g_gametype_olympics.c` | Fases de la ronda, formatos, ganchos del juego y comandos. Une las tablas de pruebas de cada familia al arrancar. |
| `code/game/g_oly_ev_jump.c`, `_course.c`, `_arena.c`, `_weapon.c`, `_aim.c`, `_team.c` | Las pruebas de cada familia: su lógica, su piloto de bots y su tabla. `_team.c` tiene además los equipos y los puntos del pentatlón. |
| `code/game/g_oly_generic.c` | Partes comunes (O-28): equipamiento por prueba, recorridos con puertas, dianas y medidas; la vista en solitario (O-39). |
| `code/game/g_olympics_local.h` | Tipos y funciones que comparten los ficheros de arriba. |
| `code/game/g_olympics_marks.h` | Reglas puras (puertas, impactos, penalizaciones, precisión, textos de las pruebas), cubiertas por el test de récords. |
| `code/game/g_olympics_records.c` | Récords, marcas personales y medallas por SteamID. |
| `code/game/g_olympics_physics.c`, `g_olympics_physics.h` | `oly_physics`: presets VQ3 y CPM, huella de las reglas y migración de claves antiguas. |
| `code/game/g_olympics_ghost.c`, `g_olympics_ghostfile.c`, `g_olympics_ghost.h` | El fantasma (O-52): grabación, reproducción y comandos; el formato del fichero (sin llamadas al motor, con su test). |
| `code/game/g_olympics_stations.c` | Estaciones por mapa (`olympics/maps/<mapa>.json`). |
| `code/game/g_olympics_json.c` | Lector JSON. |
| `code/cgame/cg_olympics.h`, `cg_servercmds.c` | Lado cliente: HUD, clasificación y, desde O-48, la cola del locutor (`olyann`). |
| `misc/olympics/announcer/` | Los clips del locutor y el script que los genera (O-48). |
| `tests/olympics_records_regression.c` | Tests de récords y estaciones. |
| `code/game/g_olympics_chat.c`, `g_olympics_chatparse.c`, `g_olympics_chatparse.h` | Comandos de chat (`!h`, `!vote`…, O-50): el parser estricto y lo que hace cada comando. |
| `tests/olympics_chat_regression.c` | Test y fuzz del parser de comandos de chat contra entradas hostiles. |
| `tests/olympics_ghost_regression.c` | El fichero del fantasma: ida y vuelta, y ficheros rotos (truncados, bytes cambiados, fuzzing). |

### Regenerar el estadio

```
cd misc/olympics/stadium
cc -DQAGAME -O2 -I../../../code/game jumpsim.c ../../../code/game/bg_{pmove,slidemove,misc}.c \
   ../../../code/qcommon/q_{math,shared}.c -lm -o ../../../build/jumpsim
python3 design_levels.py ../../../build/jumpsim      # niveles de plataformas -> platform_levels.json
Q3MAP2=/ruta/a/q3map2 ./build_stadium.sh             # .map -> BSP (Quake Live, v47) -> oly_stadium.pk3
```

- `gen_stadium.py` construye el mapa a partir de los módulos de `venues/`, uno por sede: `bowl.py` (óvalo, gradas, pruebas de pista), `infield.py` (vestíbulo, pasillos de salto, cohete), `basement.py` (hielo y plataformas), `park.py` (parque, parcelas y teletransportes) y una por parcela (`range.py`, `tower.py`, `jumps.py`, `circuit.py`, `rink.py`), más `slide.py` (la vuelta deslizante alrededor del estadio, O-44) y `tunnel.py` (el túnel de armas bajo ella, O-45). `kit.py` tiene el escritor del `.map`, las texturas y las vallas de salida; `shaders.py`, nuestros shaders. Cada módulo de sede devuelve sus estaciones. Hay que editar los scripts, nunca el `.map` generado.
- q3map2 se usa con `-game quakelive`. Con `quake3` sale un BSP v46 que OpenQL no carga.
- En macOS q3map2 necesita `-threads 1` (con más hilos, vis y light caen con bus error). En Linux `build_stadium.sh` usa un hilo por CPU; `Q3MAP2_THREADS=N` lo cambia, y `BSPC_THREADS=N` hace lo mismo con mbspc (por defecto 1). `OLY_VIS=fast` hace un vis rápido y tosco, pero desde O-41 el vis completo tarda un segundo.
- Casi todos los brushes son detail (`kit.py`: `prism` por defecto, `box(..., detail=True)`). Estructurales solo el casco, la losa del suelo, la roca del sótano y la rampa del vestíbulo: son los que cierran el mapa. Un brush nuevo que no cierre nada debe ser detail. El mapa trocea el mundo en columnas de 1024 (`"_blocksize" "1024 1024 0"`), sin cortes en altura.
- `QL_BASEPATH` es la instalación de Quake Live con `baseq3/pak00.pk3` (solo se lee). Por defecto, `~/Library/Application Support/ioquakelive` en macOS y `~/.steam/steam/steamapps/common/Quake Live` en Linux. `smoke.sh` le pasa al motor una copia temporal con enlaces a su `baseq3` y al `iobin.pk3` de la build, porque el motor solo carga `iobin.pk3` desde `fs_basepath` (o, solo en macOS, desde la carpeta del ejecutable).
- La bandera del salto de longitud usa el shader opaco `textures/oly/flag_red`, y las banderas de las estaciones (salida y líneas) el blanco `textures/oly/flag_white`. Van en el pk3 del estadio (`SHADERS` en `gen_stadium.py`, `OLY_FLAG_SHADER` y `OLY_FLAG_WHITE_SHADER` en `bg_public.h`). En mapas sin esos shaders se ve la bandera de serie.

### Consola del servidor dedicado

Los mensajes de la ronda van al chat de cada jugador uno a uno, no como difusión: un servidor dedicado repetiría en su consola cada mensaje difundido. En la consola (y en `games.log`) cada uno tiene en cambio su línea de log, fácil de leer con un script:

| Línea | Cuándo |
|---|---|
| `Olympics: intro\|practice\|active\|podium <prueba> (<clave>)` | Empieza cada fase. |
| `Olympics: mark <prueba> <fase> <marca> <nombre>` | Un salto de longitud válido (la marca en milésimas: 6680 son 6,68 m). |
| `Olympics: foul <prueba> <fase> <marca\|-> <nombre>: <motivo>` | Un salto nulo, con la distancia si se pudo medir. |
| `Olympics: takeoff <prueba> <fase> <hops> <nombre>` | Con estación, el salto pasa la línea en el aire: cuántas veces tocó el suelo en la carrera antes. |
| `Olympics: left <prueba> <segundos>` | Quedan 30 o 10 segundos de competición. |
| `Olympics: out <prueba> <quedan> left <nombre>` | Alguien queda eliminado. |
| `Olympics: record <clave> verified\|unverified <marca> <nombre>` | Nuevo récord del servidor. |
| `Olympics: ghost saved\|on\|off\|clear ...` | El fantasma de la prueba (O-52), ver [Fantasma](#fantasma-o-52). |
| `Olympics: heat again <prueba> <tanda>` | Una pausa paró la tanda y se repite. |
| `Olympics: results <clave>, <n> players` y `Olympics: <puesto> <steamid> <nombre> <marca>` | Clasificación al llegar al podio. |

### Formato de las estaciones

```json
{"stations": {
  "longjump": {"start": {"x": -2432, "y": 1600, "z": 24, "yaw": 0},
               "mark":  {"x": 0, "y": 1600, "z": 24, "yaw": 0}, "width": 128, "back": 64},
  "platforms": {"start": {...},
                "series": [{"name": "white", "start": {...},
                            "plats": [[x0, y0, z0, x1, y1, z1], ...]}]}
}}
```

- Los puntos son posiciones de un jugador de pie (suelo + 24).
- `yaw` es la dirección en la que se avanza.
- `width` es el medio ancho de la línea.
- `back` (opcional) es cuánto llega la zona de salida por detrás de `start`; detrás de eso el intento se anula. Sin él, 64 u. Entra en el id de la estación, así que cambiarlo empieza récords nuevos.
- `gates` (opcional, O-28): puertas que hay que pasar en orden entre la salida y la meta, `{"x", "y", "z", "yaw", "width", "height"}`. Pasar junto a una o saltársela es falta o suma segundos, según la prueba.
- `targets` (opcional, O-28): dianas, `{"x", "y", "z", "shape": "sphere"|"box", "size", "delay", "up", "path": [[x, y, z], ...], "speed", "launch": [vx, vy, vz], "model"}`: tamaño del impacto, cuándo aparecen y cuánto duran, un recorrido en bucle o un lanzamiento con gravedad. La prueba las crea para cada jugador (solo él las ve y solo cuentan sus disparos) o para todos.
- `spawns` (opcional, O-28): puntos de aparición durante las rondas de la prueba; sin ellos, la salida.
- Las puertas y las dianas entran en el id de la estación; los puntos de aparición no.

### Cada prueba se explica sola (O-28)

Cada prueba tiene `brief` (una línea de chat con el título), `rules` (como mucho cuatro líneas de chat) y, si hace falta, `howto` (la técnica, una línea). El juego las revisa al cargar el mapa y escribe `olympics: N events checked, 0 with bad texts, 0 without a station here`; `check.sh` falla si alguna prueba no cumple o si una prueba que necesita estación no la tiene en el fichero del estadio. La API para añadir pruebas está en `docs/olympics/BACKLOG.md` (O-28).
