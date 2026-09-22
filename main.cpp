#include <iostream>
#include <string>
#include <stdexcept>
#include <algorithm>
#include <fstream>
#include <cstdlib>
#include <thread>
#include <chrono>
#include <ctime>
#include <cstdio>
#include <array>

#ifdef _WIN32
#include <windows.h>
#endif

// Глобальні змінні
std::string currentCity = "";
std::string savedChatId = "";
long long lastWeatherMessageId = 0; // Для видалення старого повідомлення погоди

// Збереження міста у файл
void saveCityToFile() {
    std::ofstream out("city.txt");
    if (out.is_open()) {
        out << currentCity;
        out.close();
    }
}

// Завантаження міста з файлу
void loadCityFromFile() {
    std::ifstream in("city.txt");
    if (in.is_open()) {
        std::getline(in, currentCity);
        in.close();
    }
}

// Збереження ID останнього повідомлення погоди для видалення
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

std::string execCurl(const std::string& url) {
    std::string cmd = "curl -s \"" + url + "\"";
    std::array<char, 128> buffer;
    std::string result = "";
    
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return "";
    
    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
        result += buffer.data();
    }
    pclose(pipe);
    return result;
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

// Функція надсилання повідомлення, яка повертає ID надісланого повідомлення (щоб потім можна було видалити)
long long sendMessageAndGetId(const std::string& token, const std::string& chatId, const std::string& text) {
    if (chatId.empty()) return 0;

    std::ofstream out("send_msg.txt", std::ios::binary);
    if (out.is_open()) {
        out << text;
        out.close();
    }

#ifdef _WIN32
    std::string nullDev = "nul";
#else
    std::string nullDev = "/dev/null";
#endif

    // Використовуємо формат звичайного текста або markdown (тут краще без маркдану для чистого виводу погоди wttr.in)
    std::string cmd = "curl -s -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMessage\" -F \"chat_id=" + chatId +
                      "\" -F \"text=<send_msg.txt\"";
    
    // Зберігаємо відповідь Telegram, щоб витягнути message_id
    std::string response = execCurl("curl -s -X POST \"https://api.telegram.org/bot" + token +
                                    "/sendMessage\" -F \"chat_id=" + chatId +
                                    "\" -F \"text=<send_msg.txt\"");
    
    std::string msgIdStr = extractJsonValue(response, "message_id");
    if (!msgIdStr.empty()) {
        try {
            return std::stoll(msgIdStr);
        } catch (...) {}
    }
    return 0;
}

// Функція для видалення старого повідомлення бота
void deleteMessage(const std::string& token, const std::string& chatId, long long messageId) {
    if (chatId.empty() || messageId == 0) return;
#ifdef _WIN32
    std::string nullDev = "nul";
#else
    std::string nullDev = "/dev/null";
#endif
    std::string url = "https://api.telegram.org/bot" + token + "/deleteMessage?chat_id=" + chatId + "&message_id=" + std::to_string(messageId);
    execCurl(url);
}

std::string getWeatherHourly() {
    if (currentCity.empty()) {
        return "⚠️ Спочатку вкажіть місто! Напишіть, наприклад:\n`Місто Київ` або `Місто Львів`";
    }

    // Запит до wttr.in у форматі детального текстового прогнозу погоди на день (з годинами та опадами)
    std::string url = "https://wttr.in/" + currentCity + "?format=3&lang=uk";
    std::string content = execCurl("https://wttr.in/" + currentCity + "?0&lang=uk");

    if (!content.empty() && content.find("<html>") == std::string::npos) {
        return "🌤 *Детальний прогноз погоди (" + currentCity + ")*:\n```\n" + content + "\n```";
    }

    return "❌ Не вдалося знайти інформацію для міста: *" + currentCity + "*. Перевірте правильність написання.";
}

long long getInitialOffset(const std::string& token) {
    std::string content = execCurl("https://api.telegram.org/bot" + token + "/getUpdates?offset=-1");
    std::string lastId = extractJsonValue(content, "update_id");
    if (!lastId.empty() && lastId != "0") {
        try {
            return std::stoll(lastId) + 1;
        } catch (...) {
            return 0;
        }
    }
    return 0;
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::string token = "8659591310:AAE6t8dnwTp6ge51kVrovxksv579zQWuycw";
    
    // Завантажуємо збережені дані
    loadCityFromFile();
    loadWeatherMsgId();

    long long currentOffset = getInitialOffset(token);
    long long lastProcessedUpdateId = -1;

    bool morningSentToday = false;
    bool deletionDoneToday = false;

    std::cout << "=== Бот Живчик успішно запущено та готовий до роботи! ===" << std::endl;

    while (true) {
        auto now = std::chrono::system_clock::now();
        std::time_t now_c = std::chrono::system_clock::to_time_t(now);
        std::tm* localTime = std::localtime(&now_c);

        int currentHour = localTime->tm_hour;
        int currentMinute = localTime->tm_min;
        int currentDay = localTime->tm_mday;

        static int lastCheckedDay = -1;
        if (lastCheckedDay != currentDay) {
            morningSentToday = false;
            deletionDoneToday = false;
            lastCheckedDay = currentDay;
        }

        // О 6:30 ранку — видаляємо попереднє повідомлення про погоду
        if (currentHour == 6 && currentMinute == 30 && !deletionDoneToday && !savedChatId.empty()) {
            if (lastWeatherMessageId != 0) {
                deleteMessage(token, savedChatId, lastWeatherMessageId);
                saveWeatherMsgId(0);
            }
            deletionDoneToday = true;
        }

        // О 7:00 ранку — надсилаємо свіжу погоду на цілий день
        if (currentHour == 7 && currentMinute == 0 && !morningSentToday && !savedChatId.empty()) {
            if (!currentCity.empty()) {
                std::string morningWeather = "🌅 *Доброго ранку! Погода на сьогодні:*\n\n" + getWeatherHourly();
                long long newMsgId = sendMessageAndGetId(token, savedChatId, morningWeather);
                if (newMsgId != 0) {
                    saveWeatherMsgId(newMsgId);
                }
                morningSentToday = true;
            }
        }

        std::string content = execCurl("https://api.telegram.org/bot" + token + "/getUpdates?offset=" + std::to_string(currentOffset) + "&timeout=5");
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

                    // Перевірка на зміну міста: "місто [Назва]" або "область [Назва]"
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
                                // Замінюємо пробіли на дефіси для коректного запиту сайту погоди
                                for (char &c : rawCityName) {
                                    if (c == ' ') c = '-';
                                }

                                currentCity = rawCityName;
                                saveCityToFile(); // Зберігаємо назавжди

                                std::string replyText = "✅ Місто успішно збережено як: *" + currentCity + "*!\n\nТепер можете написати **«Погода сьогодні»**.";
                                sendMessageAndGetId(token, chatId, replyText);
                            }
                        }
                    }
                    else if (isWeatherToday) {
                        if (currentCity.empty()) {
                            sendMessageAndGetId(token, chatId, "⚠️ Ви ще не ввели місто! Напишіть у чат у такому форматі:\n`Місто Івано-Франківськ` (або будь-яке інше).");
                        } else {
                            // Якщо старе повідомлення про погоду було, перед надсиланням нового можемо видалити старе за бажанням користувача
                            if (lastWeatherMessageId != 0) {
                                deleteMessage(token, chatId, lastWeatherMessageId);
                            }

                            std::string weatherText = getWeatherHourly();
                            long long newMsgId = sendMessageAndGetId(token, chatId, weatherText);
                            if (newMsgId != 0) {
                                saveWeatherMsgId(newMsgId);
                            }
                        }
                    }
                    else if (cleanText == "команди" || cleanText == "/help") {
                        std::string help = 
                            "🤖 *Команди бота:*\n\n"
                            "1. `Місто [Назва]` — встановити своє місто (працює для будь-якого міста світу)\n"
                            "2. `Погода сьогодні` (або просто `Погода`) — отримати погоду на весь день по годинах\n";
                        sendMessageAndGetId(token, chatId, help);
                    }
                }
            } catch (...) {}
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }

    return 0;
}
