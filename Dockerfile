# ---- збірка ----
FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY zhyvchyk_bot.cpp .
RUN g++ -std=c++17 -O2 -o bot zhyvchyk_bot.cpp

# ---- запуск ----
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends curl ca-certificates tzdata \
    && rm -rf /var/lib/apt/lists/*
# Без цього "07:00" буде за UTC (тобто 10:00 у Києві)
ENV TZ=Europe/Kyiv
WORKDIR /app
COPY --from=build /src/bot /app/bot
CMD ["./bot"]
