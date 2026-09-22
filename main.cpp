#include <iostream>
#include <string>
#include <fstream>
#include <algorithm>
#include <thread>
#include <chrono>
#include <cstdio>
#include <array>

#ifdef _WIN32
#include <windows.h>
#endif

std::string currentCity = "";
std::string savedChatId = "";
long long lastWeatherMessageId = 0;

// Більш надійний метод виконання curl через тимчасовий файл (обходить проблеми з popen у деяких середовищах)
std::string execCurl(const std::string& url) {
    std::string tempFilename = "curl_temp_" + std::to_string(rand()) + ".txt";
    std::string cmd = "curl -s \"" + url + "\" > " + tempFilename;
    
    int sysCode = system(cmd.c_str());
    if (sysCode != 0) {
        // Якщо curl не знайдено в системі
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

void saveWeatherMsgId(long long msgId) {
    lastWeatherMessageId = msgId;
    std::ofstream out("weather_msg_id.txt");
    if (out.is_open()) {
        out << lastWeatherMessageId;
        out.close();
    }
}

void loadWeatherMsgId() {
    std::ifstream in("weather_msg_id.txt");
    if (in.is_open()) {
        in >> lastWeatherMessageId;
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

                if (high >= 0xD800 && high <= 0xDBFF && i + 11 < len && input[i + 6] == '\\' && input[i + 7] == 'u') {
                    unsigned int low = (unsigned int)std::stoul(input.substr(i + 8, 4), nullptr, 16);
                    if (low >= 0xDC00 && low <= 0xDFFF) {
                        unsigned int codepoint = 0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00);
                        result += (char)(0xF0 | (codepoint >> 18));
                        result += (char)(0x80 | ((codepoint >> 12) & 0x3F));
                        result += (char)(0x80 | ((codepoint >> 6) & 0x3F));
                        result += (char)(0x80 | (codepoint & 0x3F));
                        i += 11;
                        continue;
                    }
                }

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
            } else if (input[i + 1] == 'r') {
                result += '\r';
                i += 1;
            } else if (input[i + 1] == 't') {
                result += '\t';
                i += 1;
            } else if (input[i + 1] == '"' || input[i + 1] == '\\' || input[i + 1] == '/') {
                result += input[i + 1];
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

    std::string response = execCurl("https://api.telegram.org/bot" + token +
                                    "/sendMessage?chat_id=" + chatId + "&text=Otsylka"); // спрощений варіант без файлу для стабільності
    
    // Альтернативна відправка через POST запит з файлом даних
    std::string tempResFile = "send_res.txt";
    std::string cmd = "curl -s -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMessage\" -F \"chat_id=" + chatId +
                      "\" -F \"text=<send_msg.txt\" > " + tempResFile;
    system(cmd.c_str());

    std::ifstream resFile(tempResFile);
    std::string respJson = "";
    if (resFile.is_open()) {
        respJson.assign((std::istreambuf_iterator<char>(resFile)), std::istreambuf_iterator<char>());
        resFile.close();
    }
    remove(tempResFile.c_str());

    std::string msgIdStr = extractJsonValue(respJson, "message_id");
    if (!msgIdStr.empty()) {
        try {
            return std::stoll(msgIdStr);
        } catch (...) {}
    }
    return 0;
}

void deleteMessage(const std::string& token, const std::string& chatId, long long messageId) {
    if (chatId.empty() || messageId == 0) return;
    std::string url = "https://api.telegram.org/bot" + token + "/deleteMessage?chat_id=" + chatId + "&message_id=" + std::to_string(messageId);
    execCurl(url);
}

std::string getWeatherHourly() {
    if (currentCity.empty()) {
        return "⚠️ Спочатку вкажіть місто! Напишіть, наприклад:\n`Місто Київ` або `Місто Львів`";
    }

    std::string content = execCurl("https://wttr.in/" + currentCity + "?0&lang=uk");

    if (!content.empty() && content.find("<html>") == std::string::npos) {
        return "🌤 *Детальний прогноз погоди (" + currentCity + ")*:\n```\n" + content + "\n```";
    }

    return "❌ Не вдалося знайти інформацію для міста: *" + currentCity + "*. Перевірте правильність написання.";
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::string token = "8659591310:AAE6t8dnwTp6ge51kVrovxksv579zQWuycw";

    loadCityFromFile();
    loadWeatherMsgId();

    // Тест зв'язку при старті
    std::cout << "Перевірка зв'язку з Telegram API..." << std::endl;
    std::string testConn = execCurl("https://api.telegram.org/bot" + token + "/getMe");
    if (testConn.find("ok\":true") != std::string::npos) {
        std::cout << "[УСПІХ] Зв'язок з Telegram встановлено!" << std::endl;
    } else {
        std::cout << "[ПОМИЛКА] Немає зв'язку з Telegram! Перевірте інтернет або роботу команди curl у системі." << std::endl;
        std::cout << "Відповідь сервера: " << testConn << std::endl;
    }

    long long currentOffset = 0; 
    long long lastProcessedUpdateId = -1;

    std::cout << "=== Бот Живчик працює і слухає чат ===" << std::endl;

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

                        if (!chatId.empty()) {
                            savedChatId = chatId;
                        }

                        std::string msgText = decodeUnicode(rawMsgText);
                        std::string cleanText = normalizeText(msgText); 
                        std::string lowerRaw = toLowerUa(msgText);

                        std::cout << "Отримано повідомлення: " << msgText << std::endl;

                        bool isSetCity = (lowerRaw.rfind("місто", 0) == 0) || 
                                         (lowerRaw.rfind("city", 0) == 0) || 
                                         (lowerRaw.rfind("область", 0) == 0);

                        bool isWeatherToday = (cleanText == "погода сьогодні") || (cleanText == "погода");

                        if (isSetCity) {
                            std::string cityArg = "";
                            if (lowerRaw.rfind("місто", 0) == 0 && msgText.length() >= 10) {
                                cityArg = msgText.substr(10);
                            } else if (lowerRaw.rfind("область", 0) == 0 && msgText.length() >= 14) {
                                cityArg = msgText.substr(14);
                            } else if (lowerRaw.rfind("city", 0) == 0 && msgText.length() >= 4) {
                                cityArg = msgText.substr(4);
                            }

                            size_t firstValid = cityArg.find_first_not_of(" :\t\n\r");
                            if (firstValid != std::string::npos) {
                                std::string rawCityName = cityArg.substr(firstValid);
                                size_t lastValid = rawCityName.find_last_not_of(" \t\n\r");
                                if (lastValid != std::string::npos) {
                                    rawCityName = rawCityName.substr(0, lastValid + 1);
                                }

                                if (!rawCityName.empty()) {
                                    for (char &c : rawCityName) {
                                        if (c == ' ') c = '-';
                                    }

                                    currentCity = rawCityName;
                                    saveCityToFile();

                                    std::string replyText = "✅ Місто успішно збережено як: *" + currentCity + "*!\n\nТепер можете написати **«Погода сьогодні»**.";
                                    sendMessageAndGetId(token, chatId, replyText);
                                }
                            }
                        }
                        else if (isWeatherToday) {
                            if (currentCity.empty()) {
                                sendMessageAndGetId(token, chatId, "⚠️ Ви ще не ввели місто! Напишіть у чат у такому форматі:\n`Місто Івано-Франківськ` (або будь-яке інше).");
                            } else {
                                std::string weatherText = getWeatherHourly();
                                sendMessageAndGetId(token, chatId, weatherText);
                            }
                        }
                        else if (cleanText == "команди" || cleanText == "/help") {
                            std::string help = 
                                "🤖 *Команди бота:*\n\n"
                                "1. `Місто [Назва]` — встановити своє місто\n"
                                "2. `Погода сьогодні` (або `Погода`) — отримати погоду на день\n";
                            sendMessageAndGetId(token, chatId, help);
                        }
                    }
                } catch (...) {}
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    return 0;
}
