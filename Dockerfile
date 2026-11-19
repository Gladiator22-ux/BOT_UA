FROM debian:bookworm-slim

# g++ — зібрати бота, curl — запити до Telegram/погоди, tzdata — для TZ,
# ffmpeg + python3 — обробка відео, yt-dlp + gallery-dl — завантаження з TikTok/Instagram
RUN apt-get update && apt-get install -y --no-install-recommends \
        g++ curl ca-certificates tzdata ffmpeg python3 python3-venv \
    && python3 -m venv /opt/venv \
    && /opt/venv/bin/pip install --no-cache-dir -U "yt-dlp[default,curl-cffi]" gallery-dl \
    && rm -rf /var/lib/apt/lists/*
ENV PATH="/opt/venv/bin:${PATH}"

# Усі дані бота (олівці, дедлайни) пишуться сюди. Підключи до цієї папки постійний том!
ENV DATA_DIR=/data

WORKDIR /app
COPY main.cpp .
RUN g++ -std=c++11 -O2 -o bot main.cpp

# yt-dlp і gallery-dl оновлюємо при кожному старті (TikTok/Instagram часто міняють захист)
CMD ["sh", "-c", "[ -f /secrets/cookies.txt ] && cp /secrets/cookies.txt /data/cookies.txt; pip install --no-cache-dir -U 'yt-dlp[default,curl-cffi]' gallery-dl > /dev/null 2>&1 || true; exec ./bot"]
