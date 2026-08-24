FROM ubuntu:22.04

RUN apt-get update && apt-get install -y \
    g++ \
    cmake \
    git \
    libcurl4-openssl-dev \
    libssl-dev \
    nlohmann-json3-dev

WORKDIR /app
COPY . .

# Якщо у вас є Makefile або CMakeLists.txt:
# RUN cmake . && make
# Якщо збираєте простим g++ (замініть main.cpp та назву бібліотек при потребі):
RUN g++ main.cpp -o bot_app -lcurl -lssl -lcrypto -std=c++17

CMD ["./bot_app"]
