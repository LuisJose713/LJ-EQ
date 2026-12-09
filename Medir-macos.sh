#!/usr/bin/env bash
# Observe an already running Studio PID; never starts capture or prevents sleep.
set -euo pipefail
export LC_ALL=C
[[ "$(uname -s)" == Darwin ]] || { echo "macOS required"; exit 1; }
[[ $# -ge 3 && $# -le 5 ]] || { echo "Usage: bash Medir-macos.sh PID LABEL NEW_DIRECTORY [MINUTES=1440] [INTERVAL_SECONDS=60]"; exit 2; }
pid="$1"; label="$2"; out="$3"; minutes="${4:-1440}"; interval="${5:-60}"
[[ "$pid" =~ ^[1-9][0-9]*$ && "$label" =~ ^[A-Za-z0-9_-]+$ && "$minutes" =~ ^[1-9][0-9]{0,3}$ && "$interval" =~ ^[1-9][0-9]{0,2}$ ]] || exit 2
(( minutes<=1440 && interval>=5 && interval<=300 && interval<=minutes*60 )) || exit 2
[[ "$(ps -p "$pid" -o comm= | sed 's/^[[:space:]]*//')" == */LJEQStudio ]] || { echo "PID is not LJ-EQ Studio"; exit 2; }
identity="$(ps -p "$pid" -o lstart=)"
mkdir -m 700 "$out"
umask 077
csv="$out/samples.csv"
printf 'utc,elapsed_s,cpu_percent,rss_kib,battery_percent,power_source,gap_s\n' > "$csv"
start="$(date +%s)"; previous="$start"; deadline=$((start+minutes*60))
result=complete
trap 'echo interrupted > "$out/status.txt"; exit 130' INT TERM HUP
while :; do
  now="$(date +%s)"
  if [[ "$(ps -p "$pid" -o lstart= 2>/dev/null || true)" != "$identity" ]]; then result=process_ended; break; fi
  sample="$(ps -p "$pid" -o %cpu=,rss= 2>/dev/null || true)"
  read -r cpu rss <<< "$sample" || true
  if ! [[ "${cpu:-}" =~ ^[0-9]+([.][0-9]+)?$ && "${rss:-}" =~ ^[0-9]+$ ]]; then result=invalid_sample; break; fi
  power="$(pmset -g batt 2>/dev/null || true)"
  battery="$(printf '%s\n' "$power" | grep -Eo '[0-9]+%' | head -1 | tr -d '%' || true)"
  source=unknown
  case "$power" in *"Battery Power"*) source=battery;; *"AC Power"*) source=ac;; esac
  elapsed=$((now-start)); gap=$((now-previous))
  if (( gap<0 || gap>interval+30 )); then result=timing_gap; fi
  printf '%s,%s,%s,%s,%s,%s,%s\n' "$(date -u +%FT%TZ)" "$elapsed" "$cpu" "$rss" "$battery" "$source" "$gap" >> "$csv"
  previous="$now"
  if (( now>=deadline )); then break; fi
  sleep_for=$((deadline-now)); if (( sleep_for>interval )); then sleep_for="$interval"; fi
  sleep "$sleep_for"
done
printf '%s\n' "$result" > "$out/status.txt"
awk -F, -v label="$label" 'NR>1 {n++; cpu+=$3; if(n==1||$3>maxcpu)maxcpu=$3; if(n==1)first=$4; last=$4; if($4>maxrss)maxrss=$4; duration=$2} END {print "Scenario: "label; print "Samples: "n+0; if(n){printf "Elapsed seconds: %d\nMean sampled CPU %%: %.2f\nMax sampled CPU %%: %.2f\nFirst/last/peak RSS MiB: %.2f / %.2f / %.2f\n",duration,cpu/n,maxcpu,first/1024,last/1024,maxrss/1024}}' "$csv" > "$out/summary.txt"
cat "$out/summary.txt"
echo "Observation status: $result. Battery is whole-device, not app-attributed; CPU is sampled, not energy."
echo "Process survival is not proof of uninterrupted DSP; compare engine telemetry and listening checks."
[[ "$result" == complete ]]
