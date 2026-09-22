# Використовуємо легкий образ Linux із встановленим GCC
FROM gcc:latest

# Встановлюємо libcurl для роботи з мережею (curl)
RUN apt-get update && apt-get install -y \
    libcurl4-openssl-dev \
    && rm -rf /var/lib/apt/lists/*

# Робоча директорія всередині контейнера
WORKDIR /app

# Копіюємо вихідний код та файли даних у контейнер
COPY . /app

# Компіляція C++ коду (тільки з -lcurl, без зайвих -lssl -lcrypto)
RUN g++ main.cpp -o bot_app -lcurl -std=c++17

# Запуск бота при стартові контейнера
CMD ["./bot_app"]
