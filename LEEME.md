# Chiaki Wii U

Juega a tu PlayStation 4 (y, en teoría, PlayStation 5) en una Wii U por la red de tu casa. Es un cliente no oficial de Uso a distancia
(Remote Play) para [Aroma](https://aroma.foryour.cafe), hecho con la librería de [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng) y el
decodificador H.264 de la propia Wii U. La imagen sale en la tele y en el GamePad a la vez.

*English: [README.md](README.md)*

![Los menús: consola encontrada, PIN, varias consolas y opciones](docs/images/menus.png)

> **Versión 1.0.** Se puede jugar en el único caso en que se ha probado: una Wii U con una PS4 Slim con jailbreak. Si el tuyo es otro, serás la primera
> persona en probarlo: mira [qué está probado](#qué-está-probado) y [cuéntanos qué tal](../../issues).

**Índice:** [Qué está probado](#qué-está-probado) · [Instalar](#instalar) · [Tu ID de cuenta](#tu-id-de-cuenta) · [Vincular](#vincular) ·
[Jugar](#jugar) · [Opciones](#opciones) · [Actualizar](#actualizar) · [Si algo falla](#si-algo-falla) · [**Cómo funciona**](#cómo-funciona) · [**Compilar**](#compilar) ·
[**Hacer tu propia versión**](#hacer-tu-propia-versión) · [Probar sin consola](#probar-sin-consola) ·
[Lo que nos enseñó la Wii U](#lo-que-nos-enseñó-la-wii-u) · [Licencia](#licencia-y-créditos)

## Qué está probado

| Caso | Estado |
| --- | --- |
| Wii U con Aroma + PS4 Slim con firmware 14.02 y **jailbreak** (GoldHEN), cuenta local activada con Apollo Save Tool | **Funciona**: imagen, sonido y botones |
| La misma PS4 con un usuario que antes había iniciado sesión en PSN. La PS4 *no* estaba conectada a los servicios de Sony | **Funciona** (ID sacado también con Apollo) |
| PS4 **sin** jailbreak | Sin probar. [Cómo intentarlo](#b-consola-sin-jailbreak) |
| PS4 conectada a PSN | Sin probar |
| PS5, con o sin jailbreak | Sin probar. Mira los [límites conocidos](#límites-conocidos) |
| PS4 con firmware anterior a 8.0 | Sin probar |
| Encender la consola desde reposo, código de acceso de la consola, 1080p | Hecho, pero probado solo con una consola simulada |
| La resolución del GamePad (854x480) y los gestos del panel táctil (nuevo en la 1.0) | Probado solo con una consola simulada |
| Actualizar desde la app (desde la 0.8.1) | Probado con el GitHub de verdad desde una Wii U simulada; todavía no en una consola |

Solo en tu **red local**. No incluye jugar por internet.

## Instalar

Necesitas una Wii U con Aroma, y la PlayStation y la Wii U en la misma red.

1. Descarga `Chiaki-WiiU-v1.0.0.zip` de [Releases](../../releases) y descomprímelo en la raíz de la tarjeta SD. Debe quedarte
   `SD:/wiiu/apps/chiaki/chiaki.wuhb`.
2. Abre **Chiaki Wii U** en el menú de la Wii U.

No hace falta ningún archivo de configuración: todo se hace desde la app.

## Tu ID de cuenta

El Uso a distancia te reconoce por el **ID de cuenta** de 8 bytes de tu usuario de PlayStation, no por su nombre. Se escribe una vez y la app lo guarda.
Vale escrito de las dos maneras:

- 16 cifras hexadecimales, como lo enseña Apollo Save Tool: `0123456789abcdef`
- 12 caracteres en base64, como lo enseña chiaki-ng: `782riWdFIwE=` (es el mismo ID que el de arriba)

Tiene que ser el ID del **mismo usuario** con el que estés en la consola al vincular.

### A. Consola con jailbreak

Es la manera que está probada, en una PS4.

1. Instala [Apollo Save Tool](https://github.com/bucanero/apollo-ps4) en la PS4 y ábrela con el usuario con el que quieras jugar.
2. En sus herramientas de usuario, mira el ID de cuenta de ese usuario. Si ya tiene uno, **solo cópialo, no lo cambies**: tus partidas y trofeos dependen de él.
3. Si es un usuario local que no tiene ninguno, actívalo ahí y reinicia la consola.

En PS4 no hace falta cuenta de PSN ni conexión con PSN. No sabemos si una cuenta local también puede usar el Uso a distancia en una PS5 con jailbreak.

### B. Consola sin jailbreak

**Todavía no está probado con esta app**, pero nada del protocolo depende del jailbreak: solo sirve para leer el ID. En una consola normal, el usuario tiene que
estar asociado a una cuenta de PSN, y el ID es el de esa cuenta. Hay tres maneras de sacarlo:

**Con una web (lo más fácil).** Abre [PSNTools](https://www.psntools.com/psn/checker/), escribe tu nombre de PSN y busca. No hay que instalar nada ni poner la contraseña. En el resultado, en *Account ID*, copia uno de estos dos:

- **Base64 (for Remote Play)**: 12 caracteres, acaba en `=`.
- **HEX (for Save Wizard)**: el mismo ID en 16 cifras, más fácil de escribir con el GamePad. Si te salen menos de 16, usa el otro.

El número largo de 15 a 19 cifras no vale. Es una web de terceros, sin relación con esta app ni con Sony: ve el nombre que buscas. **No le des nunca tu «NPSSO token»**, que piden otras de sus herramientas: da acceso a datos privados
de tu cuenta y para esto no hace falta.

**Con el programa chiaki-ng.** Si la web no funciona o prefieres no usarla, hay un script para cada ordenador. Copia tu línea, pégala en la aplicación *Terminal* (en Windows, en *Símbolo del sistema*) y pulsa Intro. Sale un
menú que descarga [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng), lo abre y te dice qué pulsar.

Mac con Apple Silicon (M1 o posterior), macOS 14 o posterior:

```bash
curl -fsSLO https://raw.githubusercontent.com/ChristianMassaIAB24-26/Chiaki-WiiU/main/tools/psn-id-mac-arm.sh && bash psn-id-mac-arm.sh
```

Mac con Intel, macOS 15 o posterior (con macOS 14 puede que no arranque):

```bash
curl -fsSLO https://raw.githubusercontent.com/ChristianMassaIAB24-26/Chiaki-WiiU/main/tools/psn-id-mac-intel.sh && bash psn-id-mac-intel.sh
```

Windows 10 y 11:

```bat
curl -fsSLO https://raw.githubusercontent.com/ChristianMassaIAB24-26/Chiaki-WiiU/main/tools/psn-id-windows.bat && psn-id-windows.bat
```

Linux:

```bash
curl -fsSLO https://raw.githubusercontent.com/ChristianMassaIAB24-26/Chiaki-WiiU/main/tools/psn-id-linux.sh && bash psn-id-linux.sh
```

Si no sabes qué Mac tienes, mira en el menú Apple > *Acerca de este Mac*: pone «Chip Apple…» o «Procesador… Intel». Si te equivocas, el script te dice cuál es el tuyo. Los cuatro archivos están también en
[Releases](../../releases/tag/v1.0.0); el de Windows se abre con doble clic.

La opción **2** del menú borra chiaki-ng y todo lo que ha dejado. Para volver al menú otro día, usa la misma línea. No pide permisos de administrador ni tu contraseña, y si ya usabas
chiaki-ng no toca tus ajustes. Tu sesión de Sony sigue abierta en el navegador hasta que la cierres tú.

Probado de verdad solo en un Mac con Intel, sin llegar a iniciar sesión. Los de Mac ARM y Linux se han probado simulando el ordenador, y el de Windows **todavía no se ha ejecutado**. Si te falla, [abre un issue](../../issues).

Si prefieres hacerlo a mano, instala [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng/releases), pulsa la rueda dentada y entra en *Consoles > Register New*. Junto al campo
*PSN Account-ID* hay dos botones:

- **PSN Login**: inicias sesión en la página de Sony, en tu navegador. Después la página solo dice «redirect»: copia su dirección completa, y en chiaki-ng pulsa *Click to Paste URL* y
  *Get Account ID*. No compartas esa dirección.
- **Public Lookup**: lo busca por tu ID online, sin contraseña. Lo pregunta a una web de terceros (psn.flipscreen.games), y tu privacidad de PSN tiene que dejar que cualquiera te busque.

Copia el texto del campo, que acaba en `=`, y escríbelo en la Wii U. No hace falta terminar de registrar nada en el ordenador.

**Con el script de chiaki-ng.** Necesita Python 3 con `requests`:

```bash
pip install requests
curl -O https://raw.githubusercontent.com/chiaki-ng/chiaki-ng/43728af2e639fecb8a7af1cd68c29820a40de973/scripts/psn-account-id.py
python3 psn-account-id.py
```

Te da un enlace a la página de inicio de sesión de Sony. Después de entrar, la página solo dice «redirect»: copia su dirección completa y pégala en el script. La última línea es tu ID
en base64. No compartas el resto de lo que escribe ni esa dirección: dan acceso a tu cuenta durante un tiempo.

Después, en la consola, activa el Uso a distancia (PS4: *Ajustes > Ajustes de conexión de Uso a distancia*; PS5: *Ajustes > Sistema > Uso a distancia*) y sigue los pasos
de vincular. Si lo intentas, [abre un issue](../../issues) con tu modelo, el firmware y si ha funcionado.

## Vincular

Solo una vez por consola.

1. En la PlayStation, con el usuario de ese ID, abre la pantalla del PIN de 8 cifras y déjala abierta:
   - PS4: *Ajustes > Ajustes de conexión de Uso a distancia > Añadir dispositivo*
   - PS5: *Ajustes > Sistema > Uso a distancia > Vincular dispositivo*
2. En la Wii U, la consola debería aparecer sola. Si no, elige **Añadir por IP** y escribe su dirección.
3. Pulsa A, escribe el ID de cuenta y después el PIN. Se vincula y se conecta.

Desde entonces, basta con elegir la consola y pulsar A. Si está en reposo, la app intenta encenderla. Si cambia su IP, la app la vuelve a encontrar.

## Jugar

| GamePad | PlayStation |
| --- | --- |
| B / A / Y / X | Cruz / Círculo / Cuadrado / Triángulo (por posición; en las opciones se puede cambiar a por nombre) |
| L / R, ZL / ZR | L1 / R1, L2 / R2 (no analógicos) |
| Sticks y su pulsación | Sticks, L3 / R3 |
| + / − | Options / Share |
| TV, o L + R + ZL + ZR a la vez | Botón PS |
| Pantalla táctil | Panel táctil: toda la pantalla es el panel. Deslizar = tocarlo; **un toque = pulsarlo**, en ese sitio; dejar el dedo quieto medio segundo = mantenerlo pulsado |
| **Mantener − y + durante 1,5 s**, o HOME 3 s | Volver a la lista de consolas |

En los menús: cruceta, stick o tocar para moverte, A para elegir, B para volver, **Y** vincula otra vez una consola, **X** dos veces la olvida y **+** abre las opciones.

Todavía no hay sensor de movimiento, vibración ni otros mandos.

## Opciones

| Opción | Qué es | Consejo |
| --- | --- | --- |
| Resolución | 360p, GamePad (854x480), 540p, 720p o 1080p (1080p solo en PS4 Pro y PS5) | 720p. [Sobre la del GamePad](#la-resolución-del-gamepad) |
| Imágenes por segundo | 30 o 60 | Empieza con 30 |
| Calidad (bitrate) | Automática: 2 / 3,5 / 5 / 8 Mbps según la resolución, y la mitad más a 60 | Automática |
| Sonido | Por la tele y por el GamePad | |
| Botones | Por posición o por nombre | |
| ID de cuenta | El ID de cuenta | |
| Registro para depurar | Escribe `chiaki.log` en la SD | Actívalo cuando algo falle |
| Probar esta Wii U | Prueba la red, el vídeo, el sonido y el cifrado | No hace falta para jugar |
| Buscar actualizaciones | Mira si hay una versión nueva y la instala si dices que sí | [Más abajo](#actualizar) |

#### La resolución del GamePad

La pantalla del GamePad es de 854x480. Pedir justo eso ahorra Wi-Fi si solo miras el GamePad; en la tele se ve peor que 720p. **Es un experimento**: los programas de Sony solo piden 360p, 540p, 720p y 1080p, y quien
decide es la consola. Puede aceptarla, enviar otra (la app se adapta y te lo dice al salir) o cortar la conexión: entonces usa 540p, la más parecida. Si la pruebas, [cuéntanos cuál de las tres ha sido](../../issues).

**La Wi-Fi importa más que todo lo demás.** La Wii U solo tiene 2,4 GHz. Conecta la PlayStation al router por cable o, si no puedes, a su red de 5 GHz: si las dos usan 2,4 GHz, cada
imagen pasa dos veces por el mismo aire.

### Actualizar

Desde la 0.8.1: **+**, *Buscar actualizaciones*. La app pregunta a GitHub cuál es la última versión publicada aquí, contando las preliminares. Si es más nueva que la tuya, te pregunta; con **A** la
descarga, la comprueba, la pone en el sitio de la que has abierto y te ofrece cerrarse. Al abrirla otra vez ya tienes la nueva. Tus consolas y tus opciones se conservan.

- Solo ocurre cuando tú lo pides. La app nunca busca actualizaciones por su cuenta, y a GitHub solo le llega el número de tu versión (y tu IP, como a cualquier web).
- Necesita Internet y que **la fecha de la Wii U esté bien**: sin ella no puede comprobar que quien responde es GitHub.
- No se cambia nada hasta que el archivo entero está en la SD y se ha comprobado. Si se va la luz justo en el instante del cambio, la versión de antes está en la tarjeta como `chiaki.wuhb.old`: quítale
  el `.old` con un ordenador.
- Desde la 0.8.0 o anteriores, copia a mano, una vez, el `chiaki.wuhb` nuevo encima del viejo.

### Archivos en `SD:/wiiu/apps/chiaki/`

| Archivo | Qué es |
| --- | --- |
| `chiaki.conf` | Los ajustes; los escribe la app. Se puede editar a mano: mira [chiaki.conf.example](chiaki.conf.example) |
| `consoles.conf` | Las consolas vinculadas **con sus claves. No lo compartas nunca**: quien lo tenga puede conectarse a tu consola desde tu red |
| `chiaki.log` | El registro, si está activado. Se vacía cada vez que se abre la app. Lleva la IP de tu consola |
| `pruebas.txt` | El resultado de «Probar esta Wii U» |

## Si algo falla

| Qué ves | Qué probar |
| --- | --- |
| La consola no aparece | ¿Están en la misma red? Las redes de invitados aíslan los aparatos. Usa *Añadir por IP*, sin puerto |
| No se vincula | Un PIN nuevo, con esa pantalla abierta hasta el final. El ID y el usuario de la consola tienen que coincidir. Mira que el modelo sea el correcto |
| «Uso a distancia ya está en marcha» | Hay otro dispositivo conectado, o acabas de salir: espera unos segundos |
| Cortes, cuadros, retraso | El consejo de la Wi-Fi de arriba. Después, 540p o una calidad más baja |
| No hay sonido | Debería arrancar solo en menos de un segundo |
| No se actualiza | Lo que diga la pantalla. Siempre puedes copiar a mano el `chiaki.wuhb` de [Releases](../../releases) |

Para informar de un fallo, activa *Registro para depurar*, repítelo y adjunta `chiaki.log` **antes de volver a abrir la app**. «Detallado» (2) escribe además el contenido de los paquetes,
**que puede incluir las claves de tu consola**: úsalo solo para buscar un fallo tú, y no lo publiques.

Al jugar con el registro activado, los números de arriba y las líneas `stats:` cuentan qué pasa:

| En `stats:` | Significa |
| --- | --- |
| `samples` no sube | No llega vídeo: red o protocolo |
| `samples` sube y `decoded` no | El decodificador lo rechaza |
| `wait max` alto y `waiting=0` | El retraso está en la red |
| `away max` alto y datos en `waiting` | El retraso está en esta consola: la app no lee a tiempo |
| `loss` | Paquetes perdidos, medidos |
| `decode max` | Lo que tardó la imagen más lenta de decodificar, en ms |

---

## Cómo funciona

### Las piezas

```mermaid
flowchart LR
  subgraph PS[PlayStation]
    G[Juego] --> E[H.264 + Opus]
  end
  subgraph W[Wii U]
    T[Hilo Takion<br>recibe, comprueba,<br>descifra y repara] --> V[decode.c<br>H.264 por hardware]
    T --> O[Opus] --> A[audio_ax.c<br>voces AX]
    V --> M[Hilo principal<br>app.c, gpu.c] --> S[Tele + GamePad]
    P[GamePad<br>input.c] --> M --> F[Hilo de mandos]
  end
  E -- UDP 9296 --> T
  F -- UDP 9296 --> G
```

Son tres capas, de fuera hacia dentro:

1. **`app/`**, la app: menús, qué hacer en cada momento, dibujo, vídeo, sonido, GamePad y ajustes. Escrita para este proyecto o adaptada de otros.
2. **La librería de chiaki-ng** (`lib/`), que no está aquí: `build.sh` descarga una versión exacta. Es la que habla el protocolo de Sony. La cambia
   [`patches/chiaki-ng-wiiu.patch`](patches/chiaki-ng-wiiu.patch), 11 archivos.
3. **`src/` e `include/`**, lo que une las dos con la Wii U: lo que la librería espera del sistema y la consola no tiene, o hace de otra manera.

`include/wiiu_compat.h` se incluye antes que nada en **todos** los archivos (`-include`). Cambia `recv`, `recvfrom`, `getaddrinfo`... por nuestras versiones y define
`CHIAKI_LIB_ENABLE_MBEDTLS`. Esa definición cambia el tamaño de `ChiakiSession`: la librería y la app tienen que compilarse siempre con la misma.

### Desde que abres la app hasta que juegas

`app.c` es una máquina de estados que avanza una vez por cuadro (`app_step`):

```mermaid
stateDiagram-v2
  [*] --> MENU
  MENU --> PAIRING: A en una consola sin vincular, ID y PIN
  PAIRING --> SETTLING: claves recibidas
  MENU --> FINDING: A, consola aún no vista
  MENU --> PLAYING: A, consola encendida
  FINDING --> WAKING: está en reposo
  FINDING --> PLAYING: respondió, o pasaron 3 s
  WAKING --> SETTLING: ya está encendida
  SETTLING --> PLAYING: 2 s después
  PLAYING --> MENU: − y +, o acabó la sesión
  MENU --> SELFTEST: desde las opciones
  SELFTEST --> MENU
  MENU --> UPDATING: desde las opciones
  UPDATING --> UPDATE_ASK: hay una más nueva
  UPDATE_ASK --> UPDATING: A, descargar
  UPDATING --> UPDATED: instalada, solo queda salir
  UPDATING --> MENU: nada nuevo, cancelado o con error
```

| Paso | Puerto | Qué ocurre | Dónde |
| --- | --- | --- | --- |
| Buscar | UDP 987 (PS4), 9302 (PS5) | Cada segundo se manda `SRCH` a todos y a las consolas conocidas. La respuesta dice nombre, modelo, firmware y si está encendida | `discover.c`, `consoles.c` |
| Encender | los mismos | `WAKEUP` con la credencial recibida al vincular | `discover_wake` |
| Vincular | UDP y TCP 9295 | `SRC2` / `RES2` para ver que la pantalla del PIN está abierta. Después, una petición HTTP con el ID de cuenta, cifrada con una clave hecha con el PIN. La respuesta trae `RegistKey` y `RP-Key` | librería, `regist.c` |
| Sesión | TCP 9295 | Petición HTTP con la `RegistKey`. La consola da un número de un solo uso, con el que los dos hacen las claves de esta sesión | librería, `session.c` |
| Control | TCP 9295 | Un canal cifrado que queda abierto: ID de sesión, latidos, código de acceso | librería, `ctrl.c` |
| Prueba de línea | UDP 9297 | «Senkusha»: mide la latencia y el tamaño de los paquetes | librería, `senkusha.c` |
| Partida | UDP 9296 | «Takion», parecido a SCTP: se acuerdan las claves (ECDH, secp256k1) y van el vídeo, el sonido y los mandos | librería, `takion.c`, `streamconnection.c` |

### El viaje de una imagen

1. La PS4 parte cada imagen en paquetes de unos 1400 bytes y añade algunos para corregir errores (FEC).
2. El **hilo Takion** recibe cada paquete, comprueba su firma (GMAC), los ordena (espera como mucho 16 ms a uno que llegue tarde) y los descifra (AES-CTR, con claves que otro hilo
   prepara antes).
3. Con la imagen completa, o reparada con FEC, la librería llama a `video_sample_cb` (`decode.c`). Si no se puede reparar, se avisa a la consola y se le pide una imagen entera (IDR).
4. `video_sample_cb` la copia a memoria alineada, le pone delante la cabecera si es un IDR y se la da al **decodificador por hardware** (`H264DECExecute`). Sale una textura en formato NV12.
   El tamaño se lee de la cabecera del vídeo (`sps.c`), no se da por bueno el que se pidió: decide la consola. Una imagen que no cabe en la memoria reservada (720p, o más si se pidió más) no se decodifica.
5. Hay tres texturas: la que está en pantalla, la más nueva y la que se está decodificando. Si llegan dos entre dos refrescos, solo se ve la última: menos retraso.
6. El **hilo principal** la coge en su siguiente cuadro (`video_take_frame`) y `gpu.c` la dibuja en las dos pantallas. Un shader pasa de NV12 a RGB.

**El sonido**: Opus decodifica bloques de 10 ms a 48 kHz. `audio_ax.c` los escribe en dos búferes circulares (izquierdo y derecho) que dos voces AX reproducen en bucle. Cada 3 ms, una
función mira por dónde va la reproducción, borra lo que ya ha sonado y, si los datos llegaron tarde, deja 15 ms de silencio. Si hay más de 200 ms esperando, se descarta lo que llega, para que no crezca el retraso.

**Los botones**: `input_read` lee el GamePad una vez por cuadro, `input_game` lo convierte en un `ChiakiControllerState` y la librería lo envía cuando cambia. La pantalla no sabe con cuánta fuerza se aprieta, así que `game_touchpad` distingue tocar de pulsar por el gesto. Los cambios de botones se
repiten en los paquetes siguientes, por si se pierde alguno.

**Los menús** se dibujan con ese mismo shader: las letras y los rectángulos están en un atlas gris que hace de plano «Y», y la mezcla de GX2 pone el color. El texto lo dibuja FreeType con la
fuente de la propia consola.

### Cómo se actualiza sola

Lo hace `update.c` en tres pasos, los dos primeros en su propio hilo:

1. **Preguntar.** `https://api.github.com/repos/<UPDATE_REPO>/releases` da una lista en JSON. De las versiones cuya etiqueta es exactamente `vX.Y.Z` y que llevan un archivo llamado `chiaki.wuhb` con su SHA-256, se
   elige la del número más alto y se compara con `APP_VERSION`.
2. **Descargar** a memoria. El tamaño y el SHA-256 tienen que ser los de la lista. Se escribe junto al programa abierto, acabado en `.new`, se vuelve a leer de la tarjeta y se comprueba otra vez.
3. **Cambiar** (hilo principal). Aroma mantiene abierto el `.wuhb` del programa en marcha; `aroma.c` le pregunta a su módulo `homebrew_rpx_loader` cuál es y le pide que lo suelte, igual que el actualizador oficial de
   Aroma. Después, el viejo pasa a llamarse `.old`, el nuevo coge su nombre y se borra el `.old`. Si falla el segundo cambio de nombre, se deshace el primero.

`https.c` es un cliente HTTPS pequeño: TLS 1.2 con mbedTLS, certificados comprobados con la lista de Mozilla (`certs/cacert.pem`) y redirecciones solo a `github.com` y `*.githubusercontent.com`. mbedTLS está compilado sin
fechas, así que las comprueba `check_dates`, con un día de margen porque el reloj de la consola no tiene zona horaria.

### Hilos

La Wii U tiene tres núcleos. Va primero el hilo con el número más bajo.

| Hilo | Prioridad | Trabajo |
| --- | --- | --- |
| Takion | 11 | Recibe, descifra, repara y decodifica. **En él no se puede hacer nada lento** |
| GKCrypt (2) | 12 | Preparan las claves |
| Sesión, control, reenvíos, mandos, congestión | 14 | El resto de la librería |
| Principal | 16 | Menús, GamePad, dibujo |
| Actualizador | 20 | Solo mientras busca una versión o la descarga |
| Registro | 24 | Escribe el registro en la SD cada 250 ms |

Las funciones que llama Chiaki (`video_sample_cb`, `audio_frame_cb`, `event_cb`, `regist_cb`) se ejecutan en sus hilos. Solo dejan datos para el hilo principal, que los recoge en
`app_step`. **GX2 y la creación y destrucción del decodificador se usan únicamente desde el hilo principal.**

### Seguridad

- Las claves salen del PIN y de un intercambio ECDH. Todo va firmado y cifrado por el protocolo que implementa Chiaki, el mismo del cliente de Sony.
- No conocemos ningún generador de números aleatorios del sistema en la consola. `src/wiiu_entropy.c` los hace con variaciones de tiempo mezcladas con SHA-512. Es razonable para jugar en casa; no es un generador certificado.
- Las actualizaciones llegan por HTTPS, con el certificado comprobado, y tienen que coincidir con el SHA-256 que publica GitHub. Nadie más las firma: quien controla el repositorio controla las actualizaciones.
- El registro normal no contiene el ID de cuenta, el PIN, el código de acceso ni las claves de las consolas. El detallado (2) puede contenerlos.

### Mapa del código

| Archivo | Qué hace |
| --- | --- |
| `app/main.c` | Arranca todo y lleva el bucle de cuadros |
| `app/app.c` | La máquina de estados, vincular, las sesiones y por qué acabó una |
| `app/ui.c` | Todos los menús. No sabe nada de la Wii U: devuelve acciones (`UiAction`) |
| `app/consoles.c` | La lista de consolas y `consoles.conf` |
| `app/discover.c` | Buscar y encender consolas, sin bloquear |
| `app/config.c` | `chiaki.conf` y los dos formatos del ID de cuenta |
| `app/decode.c` | Decodificador H.264 y sus texturas |
| `app/sps.c` | El tamaño de la imagen, de la cabecera del vídeo |
| `app/gpu.c`, `app/texto.c` | Dibujo con GX2 y texto |
| `app/audio_ax.c` | Sonido |
| `app/input.c` | GamePad |
| `app/net.c` | Memoria para la red y prioridad de los hilos |
| `app/proc.c` | Botón HOME y mensajes del sistema |
| `app/log.c` | Registro e informe de cuelgues |
| `app/selftest.c` | «Probar esta Wii U» |
| `app/update.c` | Buscar, descargar e instalar una versión nueva |
| `app/https.c`, `app/ca_roots.c` | Cliente HTTPS y en quién confía |
| `app/aroma.c` | Desde qué archivo se abrió el programa, y soltarlo |
| `src/wiiu_recv.c` | Recepción: alineación, tamaño del búfer y medidas |
| `src/wiiu_addr.c` | Direcciones IP sin usar el resolutor de la consola |
| `src/wiiu_entropy.c` | Números aleatorios |
| `src/chiaki_wiiu_stubs.c` | Funciones vacías de lo que no está incluido (jugar por internet) |
| `generated/` | Los mensajes del protocolo, hechos con nanopb a partir de `takion.proto` de chiaki-ng |
| `patches/` | Cambios en chiaki-ng y mbedTLS |
| `certs/` | La lista de autoridades de certificación de Mozilla, de [curl.se](https://curl.se/docs/caextract.html) |
| `test/`, `tools/`, `meta/` | Pruebas, herramientas, icono y pantallas de arranque |

Los comentarios del código explican *por qué*, no solo qué. Están en inglés, salvo los de `gpu` y `texto`, que vienen de GreenU.

## Compilar

En macOS o Linux, con [devkitPro](https://devkitpro.org/wiki/Getting_Started):

```bash
sudo dkp-pacman -S wiiu-dev ppc-freetype ppc-libopus ppc-libpng ppc-zlib ppc-bzip2 ppc-brotli
git clone https://github.com/ChristianMassaIAB24-26/Chiaki-WiiU.git
cd Chiaki-WiiU
./build.sh
```

La primera vez descarga chiaki-ng, mbedTLS y, si hace falta, una parte de wut (unos 180 MB en el disco) y tarda unos minutos. El resultado es `build/out/chiaki.wuhb`.

| Orden | Cuándo |
| --- | --- |
| `./build.sh app` | Has cambiado algo de `app/`. Tarda segundos |
| `./build.sh lib app` | Has cambiado `src/`, `include/` o la librería en `build/src/chiaki-ng` |
| `./build.sh clean` | Empezar de nuevo sin volver a descargar |

Se ha hecho en macOS con devkitPPC r51 (GCC 16.2), wut 1.9.2 y los paquetes de arriba. Otras versiones y Linux deberían valer, pero nadie lo ha comprobado. `build.sh` no necesita CMake ni Python.

## Hacer tu propia versión

Ten en cuenta la licencia: si la publicas, publica también su código fuente, con la misma licencia.

**Cambiar de dónde se actualiza. Es lo primero si la vas a publicar**, o tus usuarios se «actualizarán» a esta versión: `UPDATE_REPO`, en `app/update.h`. Después, con cada versión:

1. Sube `APP_VERSION` en `app/app.h`, tres números: `0.9.0`.
2. Publica una release en GitHub con la etiqueta `v0.9.0`, que no sea borrador, con `build/out/chiaki.wuhb` adjunto y con ese mismo nombre. No hace falta nada más: el SHA-256 lo calcula GitHub.

Una etiqueta con algo más, como `v0.9.0-beta`, no se ofrece a nadie: sirve para hacer pruebas. Para probar el actualizador, compila una versión más antigua: `APP_FLAGS='-DAPP_VERSION="0.0.1"' ./build.sh app`.

**Cambiar los botones.** `input_game`, en `app/input.c`: una línea `MAP(...)` por botón. Los de PlayStation están en `controller.h` de chiaki-ng.

**Añadir un ajuste.**

1. Un campo en `AppConfig` (`app/config.h`), su valor inicial en `config_defaults` y su línea en `config_load` (`app/config.c`).
2. En `app/ui.c`: un `OPT_...` en la lista, su nombre en `NAMES`, su ayuda en `HELP`, cómo se muestra y qué hace `change_option` con él.
3. Úsalo en `app.c` con `cfg`. Documéntalo en `chiaki.conf.example`.

**Traducirla.** Los textos están en `app/ui.c`, `app/app.c` y `target_name`, en `app/consoles.c`. Todavía no hay sistema de idiomas: una tabla de textos y una opción serían muy bienvenidas.

**Cambiar los gestos del panel táctil.** `game_touchpad` y los valores `CLICK_...`, en `app/input.c`.

**Cambiar la calidad de imagen.** `auto_bitrate` y `start_playing`, en `app/app.c`.

**Añadir un mando** (Pro Controller, Wiimote). Léelo en `input_read` con `padscore` (KPAD/WPAD) y añádelo al mismo `ChiakiControllerState` y a `menu_bits`.

**Vibración.** Chiaki ya entrega `CHIAKI_EVENT_RUMBLE` a `event_cb`, en `app.c`. Hay que pasarlo al hilo principal y a `VPADControlMotor`.

**Cambiar la librería del protocolo.** Edita `build/src/chiaki-ng`, compila con `./build.sh lib app` y guarda tus cambios con:

```bash
git -C build/src/chiaki-ng diff -- lib > patches/chiaki-ng-wiiu.patch
```

**Pasar a un chiaki-ng más nuevo.** Cambia `CHIAKI_COMMIT` en `build.sh`, borra `build/src/chiaki-ng` y compila. Si el parche no encaja, para qué sirve cada parte está en sus comentarios y
[más abajo](#lo-que-nos-enseñó-la-wii-u). Si ha cambiado `takion.proto`, haz otra vez `generated/takion.pb.*` con el generador de nanopb.

**Reglas que nos costaron caras**

- Nada lento en el hilo Takion: ni tarjeta SD, ni escribir el registro directamente, ni esperar.
- La librería y la app, con las mismas definiciones y el mismo `wiiu_compat.h`.
- Si cambias una estructura, compílalo todo otra vez: `./build.sh lib unit app`.
- Pasa la simulación antes de copiar nada a la SD.

## Probar sin consola

La mayoría de los fallos se encontraron sin una Wii U. Hay tres juegos de pruebas; necesitan haber ejecutado `./build.sh` y:

```bash
python3 -m venv .venv
.venv/bin/pip install -r test/requirements.txt
```

**Los menús, en un Mac.** `test/run.sh` compila `app.c`, `ui.c` y los demás para el Mac, con consolas simuladas y detección de errores de memoria, usa la app como lo haría una persona y deja una imagen de cada
pantalla en `build/test/shots` (`tools/screenshots.py` hace la de arriba).

**El actualizador, en un Mac.** `test/update/run.sh` ejecuta `update.c` y `https.c` contra un GitHub inventado, en el mismo ordenador, que manda certificados falsos, archivos cortados o cambiados, redirecciones a otros
sitios, silencio... Si se le añade `real`, descarga además la versión publicada del GitHub de verdad.

**El programa de verdad, en un procesador emulado.** `test/ppc/` ejecuta el código PowerPC de `chiaki.elf` con [Unicorn](https://www.unicorn-engine.org). El sistema de la consola (hilos, red, sonido) y la PS4 se
imitan en Python; no se envía nada a la red, salvo con `actualizar.py`, que pregunta al GitHub de verdad.

```bash
cd test/ppc
../../.venv/bin/python pruebas.py  ../../build/out/chiaki.elf   # cifrado y paquetes, con los casos del propio Chiaki
../../.venv/bin/python vincular.py ../../build/out/chiaki.elf   # vincular, intercambio de claves, corrección de errores
../../.venv/bin/python app.py      ../../build/out/chiaki.elf   # la app entera: buscar, vincular, jugar, mala Wi-Fi, salir
../../.venv/bin/python actualizar.py ../../build/out/chiaki.elf # actualizar, desde el menú hasta el archivo en la tarjeta
../../.venv/bin/python coste.py    ../../build/out/chiaki.elf   # cuánto trabajo da cada paquete
```

| Archivo | Qué imita |
| --- | --- |
| `emu.py` | La memoria y las llamadas al sistema |
| `hilos.py` | Hilos, cerrojos, alarmas y el tiempo |
| `ps4.py` | Una PS4: búsqueda, vinculación, sesión, control y partida, con paquetes perdidos |

Si añades campos antes de `debug` en `AppConfig`, actualiza `DEBUG_AT` en `app.py`.

Lo que no se puede probar así: la imagen en pantalla, el decodificador H.264, el sonido que se oye y la red de verdad.

**En la consola.** *Probar esta Wii U* comprueba los hilos, la red interna, el decodificador, el sonido y las pruebas de Chiaki, y anota cada paso en `pruebas.txt`. Si se cuelga, la culpable es la última línea que
empieza por `empieza`. Con la 0.8.0 termina en una consola real con todo bien menos `gkcrypt`, que era una falsa alarma: uno de sus casos impone una clave y Chiaki, con mbedTLS, la cambiaba por otra al azar. Corregido en la 0.8.1.

**Cuelgues.** La app escribe `*** CRASH` con direcciones por `OSReport` (y por UDP, con `debug_host`). Para convertirlas en nombres de función, con el `chiaki.elf` de la misma compilación:

```bash
tools/symbolize.sh build/out/chiaki.elf 0x0200abcd
```

Con `debug_host=<IP de tu ordenador>` en `chiaki.conf`, `python3 tools/logserver.py` enseña el registro en directo.

## Lo que nos enseñó la Wii U

Por si le ahorra tiempo a alguien. Visto en una consola real, salvo lo de los números aleatorios (se encontró ejecutando el programa en un procesador emulado) y lo marcado como GreenU, que lo descubrió ese proyecto.

| Problema | Qué se hizo |
| --- | --- |
| `recvfrom` puede fallar siempre con `EMSGSIZE` según dónde esté el búfer en memoria (GreenU) | Recibir siempre en un búfer alineado a 2048 y copiar |
| `SO_RCVBUF` de 102400 se rechaza con `EINVAL`. Acepta 1 MB con `SO_RUSRBUF` y memoria dada con `somemopt` | Se prueban tamaños de mayor a menor, y se sigue si no vale ninguno |
| mbedTLS no tiene de dónde sacar azar: falla cualquier número aleatorio, y con él la vinculación | `MBEDTLS_ENTROPY_HARDWARE_ALT` y `src/wiiu_entropy.c` |
| Escribir en la SD tarda milisegundos. Un registro escrito por el hilo que recibe el vídeo ocupaba el 80-100 % del tiempo al perderse paquetes, y hacía perder más | El registro se copia a memoria y lo escribe un hilo de poca prioridad |
| `send` falla con `ENOBUFS` cuando la Wi-Fi está saturada | Los mensajes fiables se guardan y se reenvían; nunca pierden su número |
| A veces AX no empieza a sonar (1 de cada 8 sesiones, causa desconocida) | Se detecta porque la reproducción no avanza, y se arranca otra vez |
| Si no se inicia AX, el sonido de carga de la Wii U se repite sin fin (GreenU) | `AXInitWithParams` cuanto antes |
| Dibujar mientras el menú HOME tiene la pantalla puede colgar la consola (GreenU) | `wiiu_proc_in_foreground` |
| No hay tuberías ni `socketpair` para despertar a un hilo que espera a la red | Un socket UDP a 127.0.0.1 y, además, una marca que se mira cada 20 ms |
| `elf2rpl` no admite variables locales de hilo | Se quitan de munit |
| Es big-endian y no tiene IPv6 | Lo primero ya lo contemplaba Chiaki. Para lo segundo, tipos vacíos en `wiiu_compat.h` |

Cuatro arreglos del código de chiaki-ng pueden servir fuera de la Wii U: un HMAC de 32 bytes escrito en 16 (`rpcrypt.c`, solo con mbedTLS), `chiaki_ecdh_set_local_key`, que ignoraba la clave que se le daba (`ecdh.c`, solo
con mbedTLS; solo la usan las pruebas), acuses con huecos que se ignoraban y envíos fallidos que dejaban un hueco en la numeración (`takion.c`).

## Límites conocidos

- **PS5**: se pide H.264 porque es lo único que decodifica la Wii U. El cliente de chiaki-ng para Switch usa H.265 en PS5, así que puede que no lo acepte.
- 1080p60 es probablemente demasiado para el decodificador: GreenU midió unos 18 ms por imagen de 1080p.
- Sin juego por internet, vibración, movimiento, micrófono, otros mandos ni otros idiomas.

## Licencia y créditos

[AGPL-3.0](LICENSE), con el permiso adicional de Chiaki para OpenSSL. Está hecho a partir de:

- [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng), de Street Pea y colaboradores, y el [Chiaki](https://git.sr.ht/~thestr4ng3r/chiaki) original, de Florian Märkl: todo el protocolo.
- [moonlight-wiiu](https://github.com/GaryOderNichts/moonlight-wiiu), de GaryOderNichts (GPL-3.0): el decodificador, el shader, la memoria de red y el manejo de HOME.
- [GreenU](https://github.com/ImperioYoshi363/GreenU), de ImperioYoshi363 (GPL-3.0-or-later): el dibujo, el texto, el diseño de los menús y buena parte de lo que aquí se sabe de la consola.
- [Apollo Save Tool](https://github.com/bucanero/apollo-ps4), de bucanero, no forma parte de esto, pero hizo posible probarlo.

El resto está en [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Adaptación de [ChristianMassaIAB24-26](https://github.com/ChristianMassaIAB24-26), escrita con ayuda de Claude (Anthropic).

Proyecto no oficial, sin relación con Sony ni Nintendo ni aprobado por ellas. PlayStation, PS4 y PS5 son marcas de Sony Interactive Entertainment. Wii U es una marca de Nintendo. Úsalo con tus propias consolas y
tu propia cuenta, y bajo tu responsabilidad.
