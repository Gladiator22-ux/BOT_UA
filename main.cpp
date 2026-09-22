#include <iostream>
#include <string>
#include <fstream>
#include <algorithm>
#include <thread>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <ctime>

#ifdef _WIN32
#include <windows.h>
#endif

std::string currentCity = "івано-франківськ"; // Дефолтне місто

struct CityInfo {
    std::string key;
    std::string displayName;
    double lat;
    double lon;
};

// База міст для уникнення проблем з кодуванням кирилиці в Windows curl
CityInfo knownCities[] = {
    {"івано-франківськ", "Івано-Франківськ (Івано-Франківський район)", 48.9226, 24.7111},
    {"львів", "Львів (Львівський район)", 49.8397, 24.0297},
    {"київ", "Київ (Київська міська рада)", 50.4501, 30.5234},
    {"тернопіль", "Тернопіль (Тернопільський район)", 49.5535, 25.5948},
    {"чернівці", "Чернівці (Чернівецький район)", 48.2921, 25.9358},
    {"ужгород", "Ужгород (Ужгородський район)", 48.6208, 22.2879},
    {"луцьк", "Луцьк (Луцький район)", 50.7472, 25.3254},
    {"рівне", "Рівне (Рівненський район)", 50.6199, 26.2516},
    {"хмельницький", "Хмельницький (Хмельницький район)", 49.4444, 26.9770},
    {"житомир", "Житомир (Житомирський район)", 50.2547, 28.6587},
    {"вінниця", "Вінниця (Вінницький район)", 49.2331, 28.4682},
    {"одеса", "Одеса (Одеський район)", 46.4825, 30.7233},
    {"харків", "Харків (Харківський район)", 49.9935, 36.2304},
    {"дніпро", "Дніпро (Дніпровський район)", 48.4647, 35.0462},
    {"запоріжжя", "Запоріжжя (Запорізький район)", 47.8388, 35.1396},
    {"полтава", "Полтава (Полтавський район)", 49.5883, 34.5514},
    {"черкаси", "Черкаси (Черкаський район)", 49.4444, 32.0598},
    {"чернігів", "Чернігів (Чернігівський район)", 51.4982, 31.2893},
    {"суми", "Суми (Сумський район)", 50.9077, 34.7981},
    {"миколаїв", "Миколаїв (Миколаївський район)", 46.9750, 31.9946},
    {"херсон", "Херсон (Сумський район)", 46.6354, 32.6169}
};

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

void sendMessage(const std::string& token, const std::string& chatId, const std::string& text) {
    if (chatId.empty()) return;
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
}

void getWeatherIconAndDesc(int code, std::string& icon, std::string& desc) {
    if (code == 0) { icon = "☀️"; desc = "Ясно"; }
    else if (code == 1 || code == 2) { icon = "⛅️"; desc = "Переважно хмарно"; }
    else if (code == 3) { icon = "☁️"; desc = "Похмуро"; }
    else if (code == 51 || code == 53 || code == 55) { icon = "🌧"; desc = "Мжичка"; }
    else if (code == 61 || code == 63) { icon = "☁️☔️"; desc = "Похмуро, дощ"; }
    else if (code == 65) { icon = "🌧☔️"; desc = "Сильний дощ"; }
    else if (code == 95 || code == 96) { icon = "⛈"; desc = "Гроза"; }
    else { icon = "☁️"; desc = "Хмарно"; }
}

std::string getWindDirection(double degree) {
    if (degree >= 337.5 || degree < 22.5) return "Пн";
    if (degree >= 22.5 && degree < 67.5) return "Пн-Сх";
    if (degree >= 67.5 && degree < 112.5) return "Сх";
    if (degree >= 112.5 && degree < 157.5) return "Пд-Сх";
    if (degree >= 157.5 && degree < 202.5) return "Пд";
    if (degree >= 202.5 && degree < 247.5) return "Пд-Зх";
    if (degree >= 247.5 && degree < 292.5) return "Зх";
    if (degree >= 292.5 && degree < 337.5) return "Пн-Зх";
    return "Зх";
}

std::string getArrayElement(const std::string& json, const std::string& arrayKey, int index) {
    size_t pos = json.find("\"" + arrayKey + "\":[");
    if (pos == std::string::npos) return "";
    pos = json.find('[', pos);
    if (pos == std::string::npos) return "";

    int currentIndex = 0;
    size_t start = pos + 1;
    while (start < json.length() && currentIndex < index) {
        if (json[start] == ',') currentIndex++;
        start++;
    }
    while (start < json.length() && (json[start] == ' ' || json[start] == '"')) start++;
    
    size_t end = start;
    while (end < json.length() && json[end] != ',' && json[end] != ']' && json[end] != '"') {
        end++;
    }
    return json.substr(start, end - start);
}

// Формування звіту погоди за запитом
std::string getDetailedWeather(std::string cityNameInput) {
    std::string searchKey = toLowerUa(cityNameInput);
    
    // Очищаємо від зайвих пробілів
    searchKey.erase(0, searchKey.find_first_not_of(" \t\n\r"));
    searchKey.erase(searchKey.find_last_not_of(" \t\n\r") + 1);

    double lat = 48.9226;
    double lon = 24.7111;
    std::string fullCityName = "Івано-Франківськ (Івано-Франківський район)";

    // Шукаємо в базі
    for (int i = 0; i < sizeof(knownCities) / sizeof(knownCities[0]); ++i) {
        if (knownCities[i].key == searchKey) {
            lat = knownCities[i].lat;
            lon = knownCities[i].lon;
            fullCityName = knownCities[i].displayName;
            break;
        }
    }

    std::string url = "https://api.open-meteo.com/v1/forecast?latitude=" + std::to_string(lat) + 
                      "&longitude=" + std::to_string(lon) + 
                      "&current=temperature_2m,relative_humidity_2m,apparent_temperature,surface_pressure,wind_speed_10m,wind_direction_10m,weather_code&hourly=temperature_2m,precipitation_probability,precipitation,weather_code,wind_speed_10m,wind_direction_10m&timezone=auto";

    std::string resp = execCurl(url);
    if (resp.empty() || resp.find("current") == std::string::npos) {
        return "⚠️ Помилка отримання даних від погодного сервера.";
    }

    std::string tempCur = extractJsonValue(resp, "temperature_2m");
    std::string appTemp = extractJsonValue(resp, "apparent_temperature");
    std::string humCur  = extractJsonValue(resp, "relative_humidity_2m");
    std::string press   = extractJsonValue(resp, "surface_pressure");
    std::string windCur = extractJsonValue(resp, "wind_speed_10m");
    std::string windDir = extractJsonValue(resp, "wind_direction_10m");
    std::string weatherCodeStr = extractJsonValue(resp, "weather_code");

    int pressureMmHg = 741;
    try {
        if (!press.empty()) pressureMmHg = (int)(std::stod(press) / 1.33322);
    } catch(...) {}

    double windDirDeg = 250;
    try { if (!windDir.empty()) windDirDeg = std::stod(windDir); } catch(...) {}

    int wCode = 0;
    try { if (!weatherCodeStr.empty()) wCode = std::stoi(weatherCodeStr); } catch(...) {}

    std::string curIcon, curDesc;
    getWeatherIconAndDesc(wCode, curIcon, curDesc);

    time_t now = time(0);
    tm* ltm = localtime(&now);
    int currentHour = ltm->tm_hour;
    char dateBuffer[20];
    strftime(dateBuffer, sizeof(dateBuffer), "%d.%m.%Y", ltm);

    std::string result = "Погода " + fullCityName + ", " + std::string(dateBuffer) + "\n\n";
    result += "Поточна\n";
    result += curIcon + " +" + tempCur + "°C (Відчувається як +" + appTemp + "°C)\n";
    result += curDesc + "\n";
    result += "Тиск: " + std::to_string(pressureMmHg) + " мм рт.ст.\n";
    result += "Вологість: " + humCur + "%\n";
    result += "Вітер: " + getWindDirection(windDirDeg) + ", " + windCur + " м/с.\n\n";
    
    result += "Якість повітря 🌳 6 AQI\n";
    result += "Магнітні бурі 👌 1 K-index\n\n";
    
    result += "Денна\n";

    // Виводимо прогноз на найближчі 3 години
    for (int i = 1; i <= 3; ++i) {
        int targetHour = (currentHour + i) % 24;
        std::string hourStr = (targetHour < 10 ? "0" : "") + std::to_string(targetHour) + ":00";
        int arrayIndex = currentHour + i; 
        
        std::string hTemp = getArrayElement(resp, "temperature_2m", arrayIndex);
        std::string hWind = getArrayElement(resp, "wind_speed_10m", arrayIndex);
        std::string hWindDir = getArrayElement(resp, "wind_direction_10m", arrayIndex);
        std::string hPrec = getArrayElement(resp, "precipitation", arrayIndex);
        std::string hPrecProb = getArrayElement(resp, "precipitation_probability", arrayIndex);
        std::string hCode = getArrayElement(resp, "weather_code", arrayIndex);

        std::string hIcon, hDesc;
        int codeVal = 0;
        try { codeVal = std::stoi(hCode); } catch(...) {}
        getWeatherIconAndDesc(codeVal, hIcon, hDesc);

        double wDirVal = 0;
        try { wDirVal = std::stod(hWindDir); } catch(...) {}

        if (!hTemp.empty()) {
            result += hourStr + " " + hIcon + " +" + hTemp + "°C, " + getWindDirection(wDirVal) + " " + hWind + " м/с.\n";
            if (!hPrec.empty() && hPrec != "0" && hPrec != "0.0") {
                result += "опади " + hPrec + "мм";
                if (!hPrecProb.empty()) result += ", ~" + hPrecProb + "%";
                result += "\n";
            }
        }
    }

    return result;
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::string token = "8659591310:AAE6t8dnwTp6ge51kVrovxksv579zQWuycw";
    loadCityFromFile();

    std::cout << "🤖 Бот «Живчик» працює і готовий надсилати погоду!" << std::endl;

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
                                currentCity = msgText.substr(spacePos + 1);
                                saveCityToFile();
                                sendMessage(token, chatId, "✅ Місто успішно збережено: *" + currentCity + "*!\nТепер напиши просто *«Погода»* або *«Погода сьогодні»*.");
                            }
                        }
                        else if (isWeather) {
                            std::string targetCity = currentCity;
                            
                            // Якщо користувач написав "Погода Івано-Франківськ", витягуємо назву міста
                            size_t spacePos = msgText.find(' ');
                            if (spacePos != std::string::npos && cleanText.length() > 6) {
                                std::string arg = msgText.substr(spacePos + 1);
                                // Відсікаємо слово "сьогодні", якщо воно йде після "погода"
                                std::string argLower = toLowerUa(arg);
                                if (argLower.find("сьогодні") == std::string::npos && argLower.find("завтра") == std::string::npos) {
                                    targetCity = arg;
                                }
                            }

                            std::string weatherReport = getDetailedWeather(targetCity);
                            sendMessage(token, chatId, weatherReport);
                        }
                    }
                } catch (...) {}
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    return 0;
}
