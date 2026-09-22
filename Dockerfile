FROM gcc:latest

# Встановлюємо лише утиліту curl в операційну систему контейнера
RUN apt-get update && apt-get install -y \
    curl \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY . /app

# Компіляція проходить миттєво без жодних додаткових бібліотек (-lcurl)
RUN g++ -std=c++17 main.cpp -o bot_app

CMD ["./bot_app"]
