FROM debian:bookworm-slim

# g++ — зібрати бота, curl — запити до Telegram/погоди,
# ffmpeg + python3 + yt-dlp — завантаження відео з TikTok/Instagram, tzdata — для змінної TZ
RUN apt-get update && apt-get install -y --no-install-recommends \
        g++ curl ca-certificates ffmpeg python3 tzdata \
    && rm -rf /var/lib/apt/lists/*

RUN curl -L https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp \
        -o /usr/local/bin/yt-dlp \
    && chmod a+rx /usr/local/bin/yt-dlp

WORKDIR /app
COPY main.cpp .
RUN g++ -std=c++11 -O2 -o bot main.cpp

# yt-dlp оновлюємо при кожному старті (TikTok/Instagram часто міняють захист)
CMD ["sh", "-c", "yt-dlp -U || true; exec ./bot"]
