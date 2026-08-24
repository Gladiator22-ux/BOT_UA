FROM ubuntu:22.04

# Оновлюємо пакети та встановлюємо g++, curl та необхідні бібліотеки
RUN apt-get update && apt-get install -y \
    g++ \
    curl \
    libcurl4-openssl-dev \
    libssl-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY . .

# Компіляція програми
RUN g++ main.cpp -o bot_app -lcurl -lssl -lcrypto -std=c++17

CMD ["./bot_app"]
