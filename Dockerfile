FROM gcc:latest

# Встановлюємо необхідні системні пакети для роботи libcurl
RUN apt-get update && apt-get install -y \
    libcurl4-openssl-dev \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY . /app

# Правильний порядок лінківки: спочатку файл, потім прапорець бібліотеки
RUN g++ -std=c++17 main.cpp -o bot_app -lcurl

CMD ["./bot_app"]
