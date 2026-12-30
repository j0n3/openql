# Servidor de Olimpiadas: arrancar, parar y actualizar

Cómo se maneja el servidor dedicado de las Olimpiadas y cómo se actualiza su instalación. Los ejemplos son los de Titan (`~/Games/openql-olympics`), pero valen para cualquier Linux con la misma estructura.

Los scripts están en el repo, en [`misc/olympics/server/`](../../misc/olympics/server/):

| Fichero | Qué es |
|---|---|
| `olympics-server.sh` | Arranca el servidor dedicado (sin ventana): `oly_stadium` en race con `oly_enable 1`. |
| `olympics-server.cfg` | Ajustes del servidor. El script lo copia al home del servidor y lo ejecuta después del `server.cfg` del motor, así que sus valores mandan. No lleva contraseñas. |
| `run.sh` | Cliente local: abre el estadio con el modo activado, con su propio home. |

Los tres van **al lado de `current/`** en la instalación, no dentro.

---

## 1. Arrancar y parar

### Con systemd (lo habitual en Titan)

Arrancar, en red local, con física CPM y 4 bots:

```sh
systemd-run --user --unit=openql-olympics-server --collect \
  -E OLY_PHYSICS=cpm -E OLY_BOTS=4 -E OLY_PORT=27960 \
  ~/Games/openql-olympics/olympics-server.sh
```

Parar (cierre limpio: el servidor guarda y sale con SIGTERM):

```sh
systemctl --user stop openql-olympics-server
```

Estado y log en directo:

```sh
systemctl --user status openql-olympics-server
journalctl --user -u openql-olympics-server -f
```

Arrancado así, el script corre en primer plano dentro de la unidad, así que **no escribe** `server-home/olympics-server.pid`. `olympics-server.sh status` y `stop` no lo ven (un `.pid` que quede ahí es de un arranque antiguo en segundo plano). Usa `systemctl`.

### Sin systemd

```sh
cd ~/Games/openql-olympics
./olympics-server.sh                      # LAN, en primer plano; Ctrl+C lo para
OLY_BACKGROUND=1 ./olympics-server.sh     # LAN, en segundo plano
./olympics-server.sh status               # ¿está en marcha? (solo el de segundo plano)
./olympics-server.sh stop                 # lo para (manda "quit" por la pipe; si no, SIGTERM)
```

### Modos

| Modo | Qué hace |
|---|---|
| `lan` (por defecto) | `dedicated 1`, `sv_master 0`: solo red local, no sale en la lista pública. |
| `internet` | `dedicated 2`, `sv_master 1`: se anuncia en el master de Steam. |

El servidor de Titan va **siempre en `lan`**.

Lo que vaya después del modo pasa al motor: `./olympics-server.sh lan +set oly_roundTime 90`.

### Variables de entorno

| Variable | Por defecto | Qué hace |
|---|---|---|
| `OLY_PHYSICS` | `cpm` | Física: `vq3` o `cpm`. Los récords se guardan aparte para cada una. |
| `OLY_BOTS` | `0` | Bots al arrancar (hasta 8). Corren las pruebas que saben, pero nunca baten récords. Se quedan aunque entre gente; se echan con `kick <nombre>`. |
| `OLY_BOT_SKILL` | `3` | Nivel de los bots, 1–5. |
| `OLY_PORT` | `27960` | Puerto UDP. |
| `OLY_RCON` | (ninguna) | Contraseña de rcon. Va por la línea de comandos y nunca se escribe en un fichero. Sin ella, rcon está apagado. |
| `OLY_HOME` | `./server-home` | Home del servidor: récords, logs, pipe. |
| `OLY_BACKGROUND` | (vacío) | `1`: arranca en segundo plano y escribe el `.pid`. |

---

## 2. Mandar comandos al servidor

El servidor lee comandos de consola de una pipe (fifo):

```sh
printf 'oly_event slidelap\n' > ~/Games/openql-olympics/server-home/baseq3/olympics-server.pipe
printf 'oly_next\n'           > ~/Games/openql-olympics/server-home/baseq3/olympics-server.pipe
printf 'oly_top\n'            > ~/Games/openql-olympics/server-home/baseq3/olympics-server.pipe
```

Si nadie lee la pipe (servidor parado), el `printf` se queda bloqueado: córtalo con Ctrl+C.

`oly_event` y `oly_next` también se pueden usar desde la consola del juego, pero solo como **admin** (O-47). Es admin el jugador local de una partida sin servidor dedicado, quien esté en `access.txt` como `admin`, y quien entre con `oly_login <clave>` si el servidor tiene `set oly_adminPassword <clave>` (en `olympics-server.cfg` o con `+set` al arrancar; vacío por defecto, sin login). El login dura hasta que el jugador sale del servidor y da los mismos permisos que un admin de `access.txt` (también `kick`). Cada intento queda en el log como `OlyAdmin: …`. Los comandos de todos los jugadores (`oly_top`, `oly_pb`, `oly_rules`…) están en el [README, §5](README.md#5-comandos).

Los jugadores pueden votar la próxima prueba desde el chat (`!vote <prueba>`, `!yes`, `!no`; O-50, ver [README, §5](README.md#comandos-de-chat-o-50)). Para controlarlo, en `olympics-server.cfg`: `set oly_allowVote 0` las desactiva (los demás comandos de chat, como `!top` o `!medals`, siguen), y `set oly_voteEvents "longjump sprint slidelap"` limita las pruebas que se pueden votar (`all` por defecto). Una votación solo elige la prueba de una ronda y nunca corta una competición en marcha; un admin la cancela con `!veto`, y `oly_event` va siempre por delante. Cada votación queda en el log como `OlyVote: …` y cada comando de chat como `OlyChat: …`. `oly_voteBots` es solo para pruebas (deja votar a los bots).

Con `OLY_RCON` puesto también vale rcon desde el juego: `/rconpassword <clave>` y `/rcon oly_event slidelap`.

---

## 3. Dónde está cada cosa

```
~/Games/openql-olympics/
├── olympics-server.sh, olympics-server.cfg, run.sh
├── installed.sha256          sha256 de todo lo instalado
├── current/                  binarios: es el directorio de trabajo y fs_basepath
│   ├── openql.x86_64, openql-vulkan.x86_64
│   ├── opengl1x86_64.so, opengl2x86_64.so, vulkanx86_64.so
│   ├── BUILD.txt             historial de cada actualización
│   └── baseq3/               iobin.pk3, pak01.pk3, cgame/qagame/ui .so
├── home/                     fs_homepath del cliente (run.sh)
│   └── baseq3/               oly_stadium.pk3 (el de verdad), módulos, configs del cliente
├── server-home/              fs_homepath del servidor (OLY_HOME)
│   └── baseq3/
│       ├── oly_stadium.pk3   enlace a home/baseq3/oly_stadium.pk3
│       ├── cgame/qagame .so
│       ├── olympics-server.cfg, olympics-server.pipe
│       ├── qconsole.log, olympics-games.log
│       └── olympics/         récords: players/, unverified/players/, unverified/guid/ y runs/ (O-53)
└── backup-AAAA-MM-DD[x]/     copia de lo sustituido en cada actualización
```

- El `pak00.pk3` de Quake Live no está aquí: el motor lo encuentra en la instalación de Steam.
- Los récords se guardan por jugador en `server-home/baseq3/olympics/players/<steamid>.json`. Las marcas de jugadores cuyo ticket de Steam no se puede comprobar van a `unverified/` (con `oly_requireSteamAuth 0`).

---

## 4. Actualizar la instalación

En Titan el árbol de compilación es `/home/j0n3/src/j0n3/openql-olympics`, un worktree desacoplado de `fork-build`.

1. **Código:**
   ```sh
   cd ~/src/j0n3/openql-olympics
   git fetch origin && git checkout --detach origin/fork-build
   ```
2. **Compilar:**
   ```sh
   make release CFLAGS=-fpermissive \
     SDL_CFLAGS=-I$PWD/code/SDL3/include SDL_LIBS=/usr/lib64/libSDL3.so.0
   ```
3. **Mapa** (unos 2 min, casi todo bspc):
   ```sh
   misc/olympics/stadium/build_stadium.sh
   ```
4. **Parar el servidor:** `systemctl --user stop openql-olympics-server`.
5. **Copia de seguridad** de todo lo que se va a sustituir en `backup-AAAA-MM-DD[a,b,…]/`, con la misma estructura (`current/`, `home/`, `server-home/`) y además los scripts, el `.cfg` e `installed.sha256`.
6. **Instalar:**
   - Binarios y **todos** los renderers en `current/`. Cliente y renderers van siempre juntos: si cambia `REF_API_VERSION`, uno viejo no carga.
   - `iobin.pk3`, `pak01.pk3` y los módulos en `current/baseq3/`.
   - Módulos también en `home/baseq3/` y `server-home/baseq3/`.
   - `oly_stadium.pk3` en `home/baseq3/` (el servidor lo enlaza).
   - Si hay nightly, copiar también `oly_stadium.pk3` a `~/Games/openql-nightly/home/baseq3/`. **No** ejecutar el `update.sh` de la nightly para esto.
7. **Registrar:** actualizar `installed.sha256` y añadir una entrada a `current/BUILD.txt` (commit, fecha, qué cambia, sha1 del pk3, carpeta de la copia).
8. **Arrancar** el servidor (§1) y comprobar en el log que escucha en el puerto, que `sv_master` es 0 y que aparecen `olympics: N stations` y `N events checked, 0 with bad texts`.

Para volver atrás: parar el servidor, copiar encima el contenido de la última `backup-*` y arrancar.

---

## 5. Juego limpio y revisión de marcas (O-53)

- **`oly_requireSteamAuth 1` en todo servidor público.** Con 0 se guardan marcas de SteamID sin comprobar (`unverified/`); con o sin él, los jugadores sin Steam van a `unverified/guid/` por su `cl_guid`, que es falsificable. Los tres almacenes nunca se mezclan, y las tablas marcan los no verificados. 0 solo tiene sentido en una LAN o en Titan sin Steam.
- **Nada se rechaza solo.** Una marca rara se guarda con señales y sale «(under review)» en las tablas hasta que un admin la revisa. Desde la pipe o la consola:
  ```sh
  printf 'oly_review list\n'                   > …/olympics-server.pipe   # todo lo que está en revisión
  printf 'oly_review list longjump\n'          > …/olympics-server.pipe   # la tabla entera, con señales
  printf 'oly_review ok longjump 1\n'          > …/olympics-server.pipe   # la marca 1 está bien
  printf 'oly_review reject longjump 1\n'      > …/olympics-server.pipe   # apartarla (no se borra)
  printf 'oly_review rejected longjump\n'      > …/olympics-server.pipe   # las apartadas, numeradas
  printf 'oly_review restore longjump 1\n'     > …/olympics-server.pipe   # devolver la apartada número 1
  ```
  Al final se puede añadir el almacén: `verified`, `unverified` o `guid` (por defecto, el del servidor según `oly_requireSteamAuth`). Un admin en el juego usa lo mismo desde su consola. Cada acción queda en `qconsole.log` como `OlyReview: …`; las señales y su significado están en el [README, Juego limpio](README.md#juego-limpio-o-53).
- **Registros de carreras:** `server-home/baseq3/olympics/runs/<almacén>/<clave>/<id>.run` (64 KB como mucho cada uno, uno por jugador y clave: el de su mejor marca). Sirven para mirar cómo se hizo una marca; el servidor ya los reproduce solo. `oly_runLogs 0` los desactiva.
- **Al instalar esta versión (O-53) se pueden borrar los récords.** La física pasa a pasos fijos de 8 ms y la huella de todas las claves cambia: las marcas de antes no se comparan con las nuevas y se quedarían en los ficheros sin salir en ninguna tabla. Con el servidor parado y después de la copia de seguridad (§4, paso 5), se puede vaciar `server-home/baseq3/olympics/` salvo `maps/` (si hay estaciones propias): `players/`, `unverified/` y `runs/`. El juego nunca borra ficheros de récords por su cuenta.

