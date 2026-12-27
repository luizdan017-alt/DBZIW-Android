#!/usr/bin/env bash
# uso: convert_videos.sh <pasta com os .SFD> <saida movies.zip>
# As mesmas opcoes do tools/movies/conv_sfd.sh do port: BASE.mp4 (audio 0) e, se houver um segundo audio, BASE_1.mp4.
set -euo pipefail
IN="$1"; ZIP="$(realpath -m "$2")"; OUT="$(mktemp -d)"
V="-c:v libx264 -preset veryfast -crf 21 -maxrate 3500k -bufsize 7000k -pix_fmt yuv420p -profile:v main -level 3.1 -r 30 -fps_mode cfr"
A="-c:a aac -b:a 160k -ac 2 -ar 48000"
shopt -s nullglob nocaseglob
n=0; bad=0
for f in "$IN"/*.sfd; do
  base="$(basename "${f%.*}" | tr '[:lower:]' '[:upper:]')"
  na=$(ffprobe -v error -select_streams a -show_entries stream=index -of csv=p=0 "$f" | wc -l)
  echo "$base ($na audio)"
  if ffmpeg -nostdin -hide_banner -loglevel error -y -i "$f" -map 0:v:0 -map '0:a:0?' $V $A -movflags +faststart "$OUT/$base.mp4"; then
    n=$((n + 1))
    if [ "$na" -ge 2 ]; then
      ffmpeg -nostdin -hide_banner -loglevel error -y -i "$OUT/$base.mp4" -i "$f" -map 0:v:0 -c:v copy -map 1:a:1 $A -movflags +faststart "$OUT/${base}_1.mp4" || bad=$((bad + 1))
    fi
  else
    rm -f "$OUT/$base.mp4"; bad=$((bad + 1)); echo "::warning::falhou: $base"
  fi
done
[ "$n" -gt 0 ] || { echo "::error::nenhum .SFD convertido (envie os arquivos da pasta USR da ISO para a release 'videos')"; exit 1; }
rm -f "$ZIP"; (cd "$OUT" && zip -q -0 "$ZIP" ./*.mp4)
echo "$n video(s) convertidos, $bad falha(s)"
