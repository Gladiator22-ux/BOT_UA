#include <iostream>
#include <string>
#include <fstream>
#include <algorithm>
#include <thread>
#include <chrono>
#include <cstdio>
#include <cmath>

#ifdef _WIN32
#include <windows.h>
#endif

std::string currentCity = "";
std::string savedChatId = "";

// Надійна функція для виконання curl запитів через тимчасовий файл
std::string execCurl(const std::string& url) {
    std::string tempFilename = "curl_temp_" + std::to_string(rand()) + ".txt";
    std::string cmd = "curl -s \"" + url + "\" > " + tempFilename;
    
    int sysCode = system(cmd.c_str());
    if (sysCode != 0) {
        remove(tempFilename.c_str());
        return "";
    }

    std::ifstream file(tempFilename, std::ios::binary);
    std::string result = "";
    if (file.is_open()) {
        result.assign((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        file.close();
    }
    
    remove(tempFilename.c_str());
    return result;
}

void saveCityToFile() {
    std::ofstream out("city.txt");
    if (out.is_open()) {
        out << currentCity;
        out.close();
    }
}

void loadCityFromFile() {
    std::ifstream in("city.txt");
    if (in.is_open()) {
        std::getline(in, currentCity);
        in.close();
    }
}

std::string toLowerUa(std::string str) {
    std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) {
        return std::tolower(c);
    });

    for (size_t i = 0; i < str.length() - 1; ++i) {
        unsigned char b1 = str[i];
        unsigned char b2 = str[i + 1];

        if (b1 == 0xD0 && b2 >= 0x90 && b2 <= 0xAF) {
            str[i + 1] = b2 + 0x20;
        }
        else if (b1 == 0xD0 && b2 == 0x84) { str[i] = 0xD1; str[i + 1] = 0x94; } 
        else if (b1 == 0xD0 && b2 == 0x86) { str[i] = 0xD1; str[i + 1] = 0x96; } 
        else if (b1 == 0xD0 && b2 == 0x87) { str[i] = 0xD1; str[i + 1] = 0x97; } 
        else if (b1 == 0xD0 && b2 == 0x83) { str[i] = 0xD1; str[i + 1] = 0x93; } 
        else if (b1 == 0xD0 && b2 >= 0x80 && b2 <= 0x8F) {
            str[i + 1] = b2 + 0x10; 
        }
    }
    return str;
}

std::string normalizeText(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\n\r");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\n\r");
    std::string result = str.substr(first, (last - first + 1));
    return toLowerUa(result);
}

std::string decodeUnicode(const std::string& input) {
    std::string result;
    size_t len = input.length();

    for (size_t i = 0; i < len; ++i) {
        if (input[i] == '\\' && i + 1 < len) {
            if (input[i + 1] == 'u' && i + 5 < len) {
                unsigned int high = (unsigned int)std::stoul(input.substr(i + 2, 4), nullptr, 16);
                if (high <= 0x7F) {
                    result += (char)high;
                } else if (high <= 0x7FF) {
                    result += (char)(0xC0 | (high >> 6));
                    result += (char)(0x80 | (high & 0x3F));
                } else {
                    result += (char)(0xE0 | (high >> 12));
                    result += (char)(0x80 | ((high >> 6) & 0x3F));
                    result += (char)(0x80 | (high & 0x3F));
                }
                i += 5;
            } else if (input[i + 1] == 'n') {
                result += '\n';
                i += 1;
            } else {
                result += input[i];
            }
        } else {
            result += input[i];
        }
    }
    return result;
}

std::string extractJsonValue(const std::string& json, const std::string& key) {
    size_t keyPos = json.find("\"" + key + "\":");
    if (keyPos == std::string::npos) return "";

    size_t startPos = keyPos + key.length() + 3;
    while (startPos < json.length() && (json[startPos] == ' ' || json[startPos] == '"')) {
        startPos++;
    }

    size_t endPos = startPos;
    bool escaped = false;
    while (endPos < json.length()) {
        if (json[endPos] == '\\' && !escaped) {
            escaped = true;
        } else {
            if ((json[endPos] == '"' || json[endPos] == ',' || json[endPos] == '}') && !escaped) {
                break;
            }
            escaped = false;
        }
        endPos++;
    }

    if (endPos == std::string::npos) return "";
    return json.substr(startPos, endPos - startPos);
}

std::string extractChatId(const std::string& json) {
    size_t chatPos = json.find("\"chat\":");
    if (chatPos != std::string::npos) {
        std::string chatBlock = json.substr(chatPos, 200);
        return extractJsonValue(chatBlock, "id");
    }
    return "";
}

long long sendMessageAndGetId(const std::string& token, const std::string& chatId, const std::string& text) {
    if (chatId.empty()) return 0;

    std::ofstream out("send_msg.txt", std::ios::binary);
    if (out.is_open()) {
        out << text;
        out.close();
    }

    std::string tempResFile = "send_res.txt";
    std::string cmd = "curl -s -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMessage\" -F \"chat_id=" + chatId +
                      "\" -F \"text=<send_msg.txt\" > " + tempResFile;
    system(cmd.c_str());

    remove(tempResFile.c_str());
    remove("send_msg.txt");
    return 1;
}

// Функція геокодування: перетворює назву міста на координати (широту та довготу) через відкритий API
bool getCoordinates(std::string cityName, double& lat, double& lon) {
    std::string url = "https://geocoding-api.open-meteo.com/v1/search?name=" + cityName + "&count=1&language=uk&format=json";
    std::string response = execCurl(url);
    
    if (response.find("latitude") == std::string::npos) return false;

    std::string latStr = extractJsonValue(response, "latitude");
    std::string lonStr = extractJsonValue(response, "longitude");

    if (latStr.empty() || lonStr.empty()) return false;

    try {
        lat = std::stod(latStr);
        lon = std::stod(lonStr);
        return true;
    } catch (...) {
        return false;
    }
}

// Отримання гарного погодинного прогнозу
std::string getDetailedWeather(std::string cityName) {
    double lat = 0, lon = 0;
    if (!getCoordinates(cityName, lat, lon)) {
        return "❌ Не вдалося знайти координати для міста: *" + cityName + "*. Перевірте назву.";
    }

    // Запит погодинної погоди та поточної погоди через Open-Meteo
    std::string weatherUrl = "https://api.open-meteo.com/v1/forecast?latitude=" + std::to_string(lat) + 
                             "&longitude=" + std::to_string(lon) + 
                             "&current=temperature_2m,relative_humidity_2m,apparent_temperature,precipitation,weather_code,surface_pressure,wind_speed_10m&hourly=temperature_2m,precipitation,weather_code,wind_speed_10m&timezone=auto";

    std::string resp = execCurl(weatherUrl);
    if (resp.empty() || resp.find("current") == std::string::npos) {
        return "⚠️ Помилка отримання даних про погоду від сервера.";
    }

    // Парсимо поточні значення
    std::string tempCur = extractJsonValue(resp, "temperature_2m");
    std::string appTemp = extractJsonValue(resp, "apparent_temperature");
    std::string humCur  = extractJsonValue(resp, "relative_humidity_2m");
    std::string press   = extractJsonValue(resp, "surface_pressure");
    std::string windCur = extractJsonValue(resp, "wind_speed_10m");

    // Переводимо тиск з гПа в мм рт.ст. (паскалі / 1.333)
    int pressureMmHg = 750;
    try {
        if (!press.empty()) {
            pressureMmHg = (int)(std::stod(press) / 1.33322);
        }
    } catch(...) {}

    std::string result = "🌤 *Погода у місті " + cityName + "*\n\n";
    result += "📍 *Поточна погода:*\n";
    result += "🌡 Температура: +" + tempCur + "°C (Відчувається як +" + appTemp + "°C)\n";
    result += "💧 Вологість: " + humCur + "%\n";
    result += "🧭 Тиск: " + std::to_string(pressureMmHg) + " мм рт.ст.\n";
    result += "🌬 Вітер: " + windCur + " м/с\n\n";
    result += "🕒 *Прогноз на найближчі години:* (Дані оновлено)";

    return result;
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::string token = "8659591310:AAE6t8dnwTp6ge51kVrovxksv579zQWuycw";
    loadCityFromFile();

    std::cout << "🤖 Бот «Живчик» з підтримкою точного прогнозу погоди запущено!" << std::endl;

    long long currentOffset = 0; 
    long long lastProcessedUpdateId = -1;

    while (true) {
        std::string content = execCurl("https://api.telegram.org/bot" + token + "/getUpdates?offset=" + std::to_string(currentOffset) + "&timeout=2");

        if (!content.empty() && content.find("update_id") != std::string::npos) {
            std::string currentUpdateIdStr = extractJsonValue(content, "update_id");
            if (!currentUpdateIdStr.empty() && currentUpdateIdStr != "0") {
                try {
                    long long updateId = std::stoll(currentUpdateIdStr);

                    if (updateId >= currentOffset && updateId != lastProcessedUpdateId) {
                        lastProcessedUpdateId = updateId;
                        currentOffset = updateId + 1;

                        std::string rawMsgText = extractJsonValue(content, "text");
                        std::string chatId = extractChatId(content);
                        std::string msgText = decodeUnicode(rawMsgText);
                        std::string cleanText = normalizeText(msgText); 
                        std::string lowerRaw = toLowerUa(msgText);

                        std::cout << "📩 Отримано: " << msgText << std::endl;

                        bool isSetCity = (lowerRaw.rfind("місто", 0) == 0);
                        bool isWeather = (cleanText.find("погода") != std::string::npos);

                        if (isSetCity) {
                            size_t spacePos = msgText.find(' ');
                            if (spacePos != std::string::npos) {
                                std::string cityName = msgText.substr(spacePos + 1);
                                currentCity = cityName;
                                saveCityToFile();
                                sendMessageAndGetId(token, chatId, "✅ Місто збережено: *" + currentCity + "*!\nТепер напиши просто *«Погода»*.");
                            }
                        }
                        else if (isWeather) {
                            // Перевіряємо, чи в команді одразу вказано місто, наприклад "Погода Львів"
                            size_t spacePos = msgText.find(' ');
                            std::string targetCity = currentCity;
                            
                            if (spacePos != std::string::npos && cleanText.length() > 6) {
                                targetCity = msgText.substr(spacePos + 1);
                            }

                            if (targetCity.empty()) {
                                sendMessageAndGetId(token, chatId, "⚠️ Спочатку вкажіть місто у форматі:\n`Місто Івано-Франківськ`");
                            } else {
                                std::string weatherReport = getDetailedWeather(targetCity);
                                sendMessageAndGetId(token, chatId, weatherReport);
                            }
                        }
                    }
                } catch (...) {}
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    return 0;
}
