#!/bin/bash
# Your PlayStation account ID, with chiaki-ng, on Macs with Apple Silicon (M1 and later).
# It downloads chiaki-ng from its official page, opens it, says what to press and, when you are done, deletes it with
# everything it left behind. It never asks for your password: you type it on Sony's page, in your browser.
#   bash psn-id-mac-arm.sh            menu
#   bash psn-id-mac-arm.sh get        download if needed, and open
#   bash psn-id-mac-arm.sh delete     delete everything       (-y: without asking)
# PSN_ID_LANG=en or es chooses the language.

# The three psn-id-*.sh are the same program: only the comment above and this line change.
FOR=mac-arm

# chiaki-ng's releases, with the SHA-256 that GitHub publishes for each file. Other than these are not accepted.
RELEASES="https://github.com/chiaki-ng/chiaki-ng/releases/download"
choose_file()
{
  case "$SYSTEM" in
    mac-arm)
      FILE=chiaki-ng-macos_arm64-Release.dmg
      if [ "$MACOS" -ge 15 ]; then VERSION=1.10.1 MB=187 SHA=cf34b0bd808177beadf42563bdca166818193f847fa6b8956bcdaafae31f7e06
      else VERSION=1.10.0 MB=199 SHA=72eed7494614477dc1012b951e90ebeb212d84cdbcfa04e16adb330a022ad467; fi ;;  # for macOS 14
    mac-intel)  # the last one there is for Intel
      FILE=chiaki-ng-macos_amd64-Release.dmg VERSION=1.10.0 MB=210 SHA=5611a01c2354f528b80651e428900c1233d3f6cd233ae90932589f20b8d10739 ;;
    linux-arm64)
      FILE=chiaki-ng.AppImage_arm64 VERSION=1.10.1 MB=158 SHA=e5d50f615f286e5ef8d6351ecc3710712a80d84bde6b7aacbe9941b87e5d9674 ;;
    linux-intel)
      FILE=chiaki-ng.AppImage_x86_64 VERSION=1.10.1 MB=163 SHA=060a39ad0a3ab6948e7ed280e07532ecfc63a9c5fb806cdeaf2a9bf6c73741d6 ;;
  esac
}

t() { if [ "$SPANISH" = 1 ]; then printf '%s\n' "$1"; else printf '%s\n' "$2"; fi; }
stop() { printf '\n'; t "$1" "$2" >&2; return 1; }

# Asks at the keyboard even if the script itself is arriving through standard input.
ask()
{
  ANSWER=
  printf '%s ' "$(t "$1" "$2")"
  if [ -t 0 ]; then read -r ANSWER; elif ! read -r ANSWER 2>/dev/null </dev/tty; then printf '\n'; return 1; fi
}

yes_to()
{
  [ "$SURE" = 1 ] && return 0
  ask "$1" "$2" || return 1
  case "$ANSWER" in [sSyY]*) return 0 ;; *) return 1 ;; esac
}

setup()
{
  case "${PSN_ID_LANG:-$(defaults read -g AppleLocale 2>/dev/null || printf '%s' "${LC_ALL:-${LANG:-}}")}" in es*) SPANISH=1 ;; *) SPANISH=0 ;; esac
  [ -n "${HOME:-}" ] && [ -d "$HOME" ] || { stop "No se sabe cuál es tu carpeta personal (HOME)." "Your home folder (HOME) is not known."; return 1; }
  # what chiaki-ng leaves outside its own folder: settings, logs, caches
  case "$(uname -s)" in
    Darwin)
      SYSTEM=mac-intel MACOS="$(sw_vers -productVersion | cut -d. -f1)"
      [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ] && SYSTEM=mac-arm  # uname says Intel under Rosetta
      FOLDER="$HOME/Library/Application Support/chiaki-wiiu-psn-id"
      TRACES=("$HOME/Library/Preferences/com.chiaki.Chiaki.plist" "$HOME/Library/Preferences/com.chiaki.pl_render_params.plist"
              "$HOME/Library/Application Support/Chiaki" "$HOME/Library/Caches/Chiaki" "$HOME/Library/Preferences/Chiaki"
              "$(getconf DARWIN_USER_CACHE_DIR)org.streetpea.chiaking") ;;
    Linux)
      case "$(uname -m)" in
        x86_64|amd64) SYSTEM=linux-intel ;;
        aarch64|arm64) SYSTEM=linux-arm64 ;;
        *) stop "chiaki-ng no existe para este procesador ($(uname -m))." "There is no chiaki-ng for this processor ($(uname -m))."; return 1 ;;
      esac
      FOLDER="${XDG_DATA_HOME:-$HOME/.local/share}/chiaki-wiiu-psn-id"
      TRACES=("${XDG_CONFIG_HOME:-$HOME/.config}/Chiaki" "${XDG_DATA_HOME:-$HOME/.local/share}/Chiaki" "${XDG_CACHE_HOME:-$HOME/.cache}/Chiaki") ;;
    *) stop "Este script es para macOS y Linux. En Windows, usa psn-id-windows.bat." "This script is for macOS and Linux. On Windows, use psn-id-windows.bat."; return 1 ;;
  esac
  local right="${SYSTEM/linux-*/linux}"
  [ "$FOR" = "$right" ] || { stop "Este no es el script de tu ordenador. El tuyo es psn-id-$right.sh" "This is not the script for your computer. Yours is psn-id-$right.sh"; return 1; }
  BEFORE="$FOLDER/before.txt"  # the traces that were there already: they are yours and are never deleted
  case "$SYSTEM" in mac-*) PROGRAM="$FOLDER/chiaki-ng.app" ;; *) PROGRAM="$FOLDER/chiaki-ng.AppImage" ;; esac
  choose_file
}

is_running() { case "$(ps -axww -o args= 2>/dev/null)" in *"$FOLDER/chiaki-ng."*) return 0 ;; *) return 1 ;; esac; }

download()  # address, file
{
  if command -v curl >/dev/null 2>&1; then curl -fL --proto '=https' --retry 2 --progress-bar -o "$2" "$1"
  elif command -v wget >/dev/null 2>&1; then wget -q --show-progress --https-only -O "$2" "$1"
  else stop "Hace falta curl o wget." "curl or wget is needed."; fi
}

sha256() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }

unpack()  # the downloaded file becomes $PROGRAM
{
  case "$SYSTEM" in
    linux-*) chmod +x "$1" && mv "$1" "$PROGRAM" ;;
    mac-*)
      local disk="$FOLDER/disk" app done=1
      mkdir -p "$disk"
      hdiutil attach "$1" -nobrowse -readonly -noautoopen -mountpoint "$disk" >/dev/null </dev/null || return 1
      app="$(find "$disk" -maxdepth 1 -name '*.app' -print -quit)"
      [ -n "$app" ] && ditto "$app" "$PROGRAM.part" && mv "$PROGRAM.part" "$PROGRAM" && done=0
      hdiutil detach "$disk" >/dev/null 2>&1 || hdiutil detach -force "$disk" >/dev/null 2>&1
      rmdir "$disk" 2>/dev/null
      rm -f "$1"
      return $done ;;
  esac
}

install()
{
  [ -e "$PROGRAM" ] && return 0
  case "$SYSTEM" in mac-*) [ "$MACOS" -ge 14 ] || { stop "chiaki-ng necesita macOS 14 o posterior." "chiaki-ng needs macOS 14 or later."; return 1; } ;; esac
  t "Se va a descargar chiaki-ng $VERSION de su página oficial en GitHub ($MB MB)." "chiaki-ng $VERSION will be downloaded from its official page on GitHub ($MB MB)."
  mkdir -p "$FOLDER" || return 1
  if [ ! -f "$BEFORE" ]; then
    local p
    for p in "${TRACES[@]}"; do [ -e "$p" ] && printf '%s\n' "$p"; done > "$BEFORE.part"
    mv "$BEFORE.part" "$BEFORE" || return 1
  fi
  local part="$FOLDER/download.part"
  if ! download "$RELEASES/v$VERSION/$FILE" "$part"; then
    rm -f "$part"
    stop "No se pudo descargar. Comprueba tu conexión a Internet." "It could not be downloaded. Check your Internet connection."
    return 1
  fi
  if [ "$(sha256 "$part")" != "$SHA" ]; then
    rm -f "$part"
    stop "El archivo descargado no es el que publicó chiaki-ng, así que se ha borrado sin abrirlo." "The downloaded file is not the one chiaki-ng published, so it was deleted without opening it."
    return 1
  fi
  t "Descargado y comprobado. Preparándolo..." "Downloaded and checked. Getting it ready..."
  unpack "$part" || { stop "No se pudo preparar el programa." "The program could not be made ready."; return 1; }
}

open_program()
{
  case "$SYSTEM" in
    mac-*) open "$PROGRAM" ;;
    linux-*)
      # an AppImage mounts itself; where that is not possible, it can also unpack itself
      { [ -e /dev/fuse ] && { command -v fusermount3 || command -v fusermount; } >/dev/null 2>&1; } || export APPIMAGE_EXTRACT_AND_RUN=1
      nohup "$PROGRAM" >"$FOLDER/chiaki-ng.log" 2>&1 </dev/null & ;;
  esac
}

steps()
{
  if [ "$SPANISH" = 1 ]; then cat <<'E'

  QUÉ HACER EN CHIAKI-NG (está en inglés)

  1. Si te pregunta algo sobre PSN o Steam al abrirse, di que no. Si el ordenador te pide
     permisos (red, micrófono), también puedes decir que no: para esto no hacen falta.
  2. Pulsa la rueda dentada de arriba a la derecha, luego «Consoles» y luego «Register New».
  3. Junto a «PSN Account-ID» hay dos botones. Usa el que prefieras:

     PSN Login       Se abre la página de Sony en tu navegador. Entra con tu cuenta. Al acabar sale
                     una página que solo pone «redirect»: copia su dirección entera, la de la barra
                     de arriba del navegador.
                     En chiaki-ng, pulsa «Click to Paste URL» y luego «Get Account ID», arriba a la
                     derecha. Esa dirección es privada: no se la pases a nadie.

     Public Lookup   Escribe tu ID online y pulsa «Submit». No pide contraseña, pero lo busca en
                     psn.flipscreen.games, que es una web de terceros, y solo te encuentra si tu
                     privacidad de PSN deja que cualquiera te busque.

  4. Copia el texto que sale en «PSN Account-ID». Son 12 caracteres y el último es «=».
     No hace falta registrar nada: ya puedes cerrar chiaki-ng.

E
  else cat <<'E'

  WHAT TO DO IN CHIAKI-NG

  1. If it asks anything about PSN or Steam when it opens, say no. If the computer asks for
     permissions (network, microphone), you can say no too: they are not needed for this.
  2. Press the gear at the top right, then "Consoles", then "Register New".
  3. Next to "PSN Account-ID" there are two buttons. Use the one you prefer:

     PSN Login       Sony's page opens in your browser. Sign in with your account. At the end there
                     is a page that only says "redirect": copy its whole address, the one in the bar
                     at the top of the browser.
                     In chiaki-ng, press "Click to Paste URL" and then "Get Account ID", at the top
                     right. That address is private: do not give it to anybody.

     Public Lookup   Type your online ID and press "Submit". It does not ask for a password, but it
                     looks for it on psn.flipscreen.games, a third-party website, and only finds you
                     if your PSN privacy settings let anyone search for you.

  4. Copy the text that appears in "PSN Account-ID". It has 12 characters and the last one is "=".
     You do not need to register anything: chiaki-ng can be closed.

E
  fi
}

# The 8 bytes in hexadecimal, last one first, as Apollo Save Tool shows them; nothing if it is not an ID.
to_hex()
{
  case "$1" in *[!A-Za-z0-9+/=]*) return 1 ;; ???????????=) ;; *) return 1 ;; esac
  local b r=
  for b in $(printf '%s' "$1" | { base64 -d 2>/dev/null || base64 -D 2>/dev/null; } | od -An -v -tx1); do r="$b$r"; done
  [ ${#r} = 16 ] && printf '%s\n' "$r"
}

check_id()
{
  local id hex
  while ask "Pega aquí el ID para comprobarlo, o pulsa Intro para saltarte este paso:" "Paste the ID here to check it, or press Enter to skip this step:"; do
    id="$(printf '%s' "$ANSWER" | tr -d '[:space:]')"
    [ -n "$id" ] || return 0
    if hex="$(to_hex "$id")"; then
      printf '\n'
      t "  Es correcto. En la Wii U puedes escribirlo de cualquiera de estas dos maneras:" "  It is right. On the Wii U you can type it in either of these two ways:"
      printf '\n      %s\n      %s   ' "$id" "$hex"
      t "(más fácil: sin mayúsculas ni símbolos)" "(easier: no capitals or symbols)"
      printf '\n'
      return 0
    fi
    t "  Eso no parece un ID: tiene que tener 12 caracteres y acabar en «=»." "  That does not look like an ID: it must have 12 characters and end in \"=\"."
  done
}

get_id()
{
  install || return 1
  steps
  if ! open_program; then stop "No se pudo abrir chiaki-ng." "chiaki-ng could not be opened."; return 1; fi
  t "chiaki-ng se está abriendo. La primera vez puede tardar un poco." "chiaki-ng is opening. The first time may take a while."
  [ "$SURE" = 1 ] && return 0
  check_id
  if yes_to "¿Borrar ya chiaki-ng y lo que ha dejado? (s/n)" "Delete chiaki-ng and what it left behind now? (y/n)"; then SURE=1; delete_all; fi
}

delete_all()
{
  if [ ! -f "$BEFORE" ]; then t "No hay nada que borrar: este script no ha instalado nada." "There is nothing to delete: this script has not installed anything."; return 0; fi
  while is_running; do
    [ "$SURE" = 1 ] && [ ! -t 0 ] && { stop "chiaki-ng está abierto: ciérralo y vuelve a intentarlo." "chiaki-ng is open: close it and try again."; return 1; }
    ask "chiaki-ng está abierto. Ciérralo y pulsa Intro (o escribe n para dejarlo):" "chiaki-ng is open. Close it and press Enter (or type n to leave it):" || return 1
    case "$ANSWER" in [nN]*) return 0 ;; esac
  done
  local p gone=() kept=()
  for p in "${TRACES[@]}"; do
    [ -e "$p" ] || continue
    if grep -qxF -- "$p" "$BEFORE"; then kept+=("$p"); else gone+=("$p"); fi
  done
  gone+=("$FOLDER")  # the last one: it has the list of what was there before
  t "Se va a borrar:" "This will be deleted:"
  printf '  %s\n' "${gone[@]}"
  if [ ${#kept[@]} -gt 0 ]; then
    t "Esto NO se toca, porque ya usabas chiaki-ng antes:" "This is NOT touched, because you were already using chiaki-ng:"
    printf '  %s\n' "${kept[@]}"
  elif [ ${#gone[@]} -gt 1 ]; then
    t "(Si después has instalado chiaki-ng por tu cuenta, también perderá sus ajustes.)" "(If you installed chiaki-ng yourself afterwards, it will lose its settings too.)"
  fi
  yes_to "¿Borrarlo? (s/n)" "Delete it? (y/n)" || { t "No se ha borrado nada." "Nothing was deleted."; return 0; }
  for p in "${gone[@]}"; do
    case "$p" in "$HOME"/*.plist) defaults delete "$(basename "$p" .plist)" >/dev/null 2>&1 ;; esac  # macOS keeps a copy in memory
    case "$p" in /*[Cc]hiaki*) rm -rf -- "$p" ;; esac
  done
  for p in "${gone[@]}"; do [ -e "$p" ] && { stop "No se pudo borrar $p" "$p could not be deleted"; return 1; }; done
  t "Borrado. No queda nada de chiaki-ng." "Deleted. Nothing of chiaki-ng is left."
}

menu()
{
  while :; do
    printf '\n'
    t "ID de cuenta de PlayStation para Chiaki Wii U" "PlayStation account ID for Chiaki Wii U"
    printf '\n'
    t "  1  Sacar mi ID (descarga chiaki-ng si hace falta, y lo abre)" "  1  Get my ID (downloads chiaki-ng if needed, and opens it)"
    t "  2  Borrar chiaki-ng y todo lo que ha dejado" "  2  Delete chiaki-ng and everything it left behind"
    t "  0  Salir" "  0  Leave"
    printf '\n'
    ask "Elige un número:" "Choose a number:" || return 1
    printf '\n'
    case "$ANSWER" in 1) get_id; SURE=0 ;; 2) delete_all ;; 0|q|'') return 0 ;; esac
  done
}

# All of it inside a function: if the download of this script is cut short, nothing is run.
main()
{
  SURE=0
  setup || return 1
  [ "${2:-}" = -y ] && SURE=1
  case "${1:-}" in
    '') menu ;;
    get) get_id ;;
    delete) delete_all ;;
    *) t "Uso: psn-id-$FOR.sh [get|delete] [-y]" "Usage: psn-id-$FOR.sh [get|delete] [-y]"; return 2 ;;
  esac
}
main "$@"
