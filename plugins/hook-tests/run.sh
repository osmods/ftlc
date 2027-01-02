#!/bin/bash
# The tests of src/plugin/hooks.h, with an ftlc that has the plugin hook-tests.cpp, and only that:
#   echo '#include "hook-tests/hook-tests.cpp"' > plugins/ftlc_plugins.inc; sh plugins/build.sh; bash plugins/hook-tests/run.sh [FILE...]
# FTLC names another compiler than ./ftlc-plugins.
# A case is some lines "//: OPTIONS", each followed by what the compiler and then the program print ("//= LINE") and how they end if
# that isn't 0 ("//! STATUS"), and the program. OPTIONS can begin with a variable of the environment (NAME=VALUE) or with ONLY=linux, ONLY=macos or
# ONLY=windows. SYSTEM=windows runs only those last ones, for a compiler that makes Windows programs on another system.
cd "$(dirname "$0")" || exit 2
ftlc=$(realpath "${FTLC:-../../ftlc-plugins}"); mkdir -p "${WORK:=../../build}"; work=$(realpath "$(mktemp -d -p "$WORK")") || exit 2; trap 'rm -r "$work"' EXIT
unset FTLC_NOCACHE; export FTLC_CACHE_DIR=$work/cache; ran=0 failed=0; shopt -s extglob
case $(uname) in Darwin) system=macos ;; MINGW* | MSYS*) system=windows ;; *) system=linux ;; esac
bad() { failed=$((failed + 1)); echo "FAILED: $*"; }
one() {  # OPTIONS EXPECTED STATUS: program $code
  local std=-std=c++23 options=$1 var= status; [ $kind = cpp ] || std=
  [ "$SYSTEM" = "" ] || [[ $options = ONLY=$SYSTEM\ * ]] || return 0
  case $options in ONLY=*) [ "${options%% *}" = ONLY=${SYSTEM:-$system} ] || return 0; options=${options#* } ;; esac
  case $options in [A-Z]*=*) var=${options%% *} options=${options#* } ;; esac
  ran=$((ran + 1)); rm -f "$work/out"; printf '%s' "$code" > "$work/case.$kind"
  (cd "$work" && env $var "$ftlc" $std -w $options case.$kind -o out || exit; [ ! -x out ] || ./out) > "$work/got" 2>&1; status=$?
  [ $status = $3 ] || bad "$f: $1: ended with $status, not $3"
  printf '%s' "$2" | cmp -s - "$work/got" || { bad "$f: $1"; printf '%s' "$2" | diff - "$work/got" | head -12 | cut -c1-150; }
}
all() { for k in "${!options[@]}"; do one "${options[k]}" "${want[k]}" ${ends[k]}; done; options=() want=() ends=() code=; }
for f in "${@:-"!(hook-tests).c*"}"; do for f in $f; do
  kind=${f##*.} options=() want=() ends=() code=
  while IFS= read -r line; do
    case $line in
    //:*) [ -z "$code" ] || all; options+=("${line#//: }") want+=("") ends+=(0) ;;
    //=*) line=${line#//=}; want[${#want[@]} - 1]+=${line# }$'\n' ;;
    //!*) ends[${#ends[@]} - 1]=${line#//! } ;;
    *) [ ${#options[@]} = 0 ] || code+=$line$'\n' ;;
    esac
  done < "$f"; all
done; done
if [ $# = 0 ]; then  # every hook has a case
  # (TOPIC.NAME: the line after a topic's struct has its name)
  hooks=$(awk '{sub(/ *\/\/.*/, "")} /^struct /{n = 0} /^ .*> +[a-z_0-9]+;$|^        [a-z_0-9]+;$/{sub(";", ""); h[n++] = $NF}
    /^FTLC_TOPIC /{sub(";", "", $3); for (i = 0; i < n; ++i) print $3 "." h[i]}' ../../src/plugin/hooks.h)
  for h in $hooks; do [ $h = driver.option ] || grep -qE -- "^//:.*--(hook|stop)=$h( |:|$)" !(hook-tests).c* || bad "no case for $h"; done
  echo "$(wc -w <<< "$hooks") hooks"
fi
echo "$ran runs, $failed failed"; [ $failed = 0 ]
