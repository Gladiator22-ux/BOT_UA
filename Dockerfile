FROM debian:bookworm-slim

# g++ — зібрати бота, curl — запити до Telegram/погоди,
# ffmpeg + python3 + yt-dlp — завантаження відео з TikTok/Instagram, tzdata — для змінної TZ
RUN apt-get update && apt-get install -y --no-install-recommends \
        g++ curl ca-certificates ffmpeg python3 python3-pip tzdata \
    && rm -rf /var/lib/apt/lists/*

# yt-dlp з curl-cffi: імітація браузера, без якої TikTok часто повертає "Unexpected response"
RUN pip3 install --no-cache-dir --break-system-packages -U "yt-dlp[default,curl-cffi]"

# Усі дані бота (оцінки, олівці, дедлайни) пишуться сюди. Підключи до цієї папки постійний том!
ENV DATA_DIR=/data

WORKDIR /app
COPY main.cpp .
RUN g++ -std=c++11 -O2 -o bot main.cpp

# yt-dlp оновлюємо при кожному старті (TikTok/Instagram часто міняють захист)
CMD ["sh", "-c", "pip3 install --no-cache-dir --break-system-packages -U 'yt-dlp[default,curl-cffi]' > /dev/null 2>&1 || true; exec ./bot"]
