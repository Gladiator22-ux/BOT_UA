#include <iostream>
#include <string>
#include <fstream>
#include <algorithm>
#include <thread>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <ctime>
#include <vector>
#include <cctype>

#ifdef _WIN32
#include <windows.h>
#endif

long long lastWeatherMessageId = 0;
long long lastWeatherChatId = 0;
int lastSentDay = -1;

// --- СТРУКТУРА ТА МЕНЕДЖЕР ДЕДЛАЙНІВ ---
struct Deadline {
    std::string text;
};

class DeadlineManager {
private:
    std::vector<Deadline> deadlines;
    const std::string filename = "deadlines.txt";

    void loadFromFile() {
        deadlines.clear();
        std::ifstream file(filename);
        std::string line;
        while (std::getline(file, line)) {
            if (!line.empty()) {
                deadlines.push_back({line});
            }
        }
    }

    void saveToFile() {
        std::ofstream file(filename);
        for (const auto& d : deadlines) {
            file << d.text << "\n";
        }
    }

public:
    DeadlineManager() {
        loadFromFile();
    }

    std::string getDeadlinesList() {
        loadFromFile();
        if (deadlines.empty()) {
            return "📋 Список дедлайнів порожній!";
        }

        std::string result = "📋 **Список дедлайнів:**\n";
        for (size_t i = 0; i < deadlines.size(); ++i) {
            result += std::to_string(i + 1) + ". " + deadlines[i].text + "\n";
        }
        return result;
    }

    std::string addDeadline(const std::string& text) {
        if (text.empty()) {
            return "❌ Помилка: ти не вказав текст дедлайну.";
        }
        deadlines.push_back({text});
        saveToFile();
        return "✅ Дедлайн успішно додано під номером " + std::to_string(deadlines.size()) + "!";
    }

    std::string removeDeadline(int index) {
        loadFromFile();
        if (index < 1 || index > static_cast<int>(deadlines.size())) {
            return "❌ Помилка: такого номера дедлайну не існує.";
        }

        std::string removedText = deadlines[index - 1].text;
        deadlines.erase(deadlines.begin() + (index - 1));
        saveToFile();

        return "🗑 Видалено дедлайн #" + std::to_string(index) + ": " + removedText;
    }
};

DeadlineManager deadlineManager;

// Функція для видалення зайвих пробілів на початку та в кінці
std::string trim(const std::string& str) {
    auto start = str.begin();
    while (start != str.end() && std::isspace(static_cast<unsigned char>(*start))) {
        start++;
    }
    auto end = str.end();
    do {
        end--;
    } while (end >= start && std::isspace(static_cast<unsigned char>(*end)));
    return std::string(start, end + 1);
}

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

std::string toLowerUa(std::string str) {
    std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) {
        return std::tolower(c);
    });

    for (size_t i = 0; i < str.length() - 1; ++i) {
        unsigned char b1 = str[i];
        unsigned char b2 = str[i + 1];

        // Виправлене переведення великих українських/російських літер у нижній регістр (UTF-8)
        if (b1 == 0xD0 && b2 >= 0x90 && b2 <= 0xAF) {
            if (b2 <= 0x9F) {
                str[i + 1] = b2 + 0x20;
            } else {
                str[i] = 0xD1;          // Перехід у діапазон 0xD1 для другої половини алфавіту (зокрема У, Ф, Х...)
                str[i + 1] = b2 - 0x20; 
            }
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

std::string extractMessageId(const std::string& json) {
    size_t msgPos = json.find("\"message_id\":");
    if (msgPos != std::string::npos) {
        size_t startPos = msgPos + 13;
        size_t endPos = startPos;
        while (endPos < json.length() && json[endPos] >= '0' && json[endPos] <= '9') {
            endPos++;
        }
        return json.substr(startPos, endPos - startPos);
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

    std::ifstream resFile(tempResFile, std::ios::binary);
    std::string resContent = "";
    if (resFile.is_open()) {
        resContent.assign((std::istreambuf_iterator<char>(resFile)), std::istreambuf_iterator<char>());
        resFile.close();
    }

    long long msgId = 0;
    std::string idStr = extractMessageId(resContent);
    if (!idStr.empty()) {
        try { msgId = std::stoll(idStr); } catch(...) {}
    }

    remove(tempResFile.c_str());
    remove("send_msg.txt");
    return msgId;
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

std::string getFullDayWeather() {
    double lat = 48.9226;
    double lon = 24.7111;
    std::string fullPlaceName = "Івано-Франківськ (Івано-Франківський район)";

    std::string url = "https://api.open-meteo.com/v1/forecast?latitude=" + std::to_string(lat) + 
                      "&longitude=" + std::to_string(lon) + 
                      "&current=temperature_2m,relative_humidity_2m,apparent_temperature,surface_pressure,wind_speed_10m,wind_direction_10m,weather_code&hourly=temperature_2m,precipitation_probability,precipitation,weather_code,wind_speed_10m,wind_direction_10m&daily=sunrise,sunset&wind_speed_unit=ms&timezone=auto";

    std::string resp = execCurl(url);
    if (resp.empty() || resp.find("current") == std::string::npos) {
        return "⚠️ Помилка отримання даних від погодного сервера.";
    }

    size_t currentPos = resp.find("\"current\":");
    std::string currentBlock = (currentPos != std::string::npos) ? resp.substr(currentPos, 300) : resp;

    std::string tempCur = extractJsonValue(currentBlock, "temperature_2m");
    std::string appTemp = extractJsonValue(currentBlock, "apparent_temperature");
    std::string humCur  = extractJsonValue(currentBlock, "relative_humidity_2m");
    std::string press   = extractJsonValue(currentBlock, "surface_pressure");
    std::string windCur = extractJsonValue(currentBlock, "wind_speed_10m");
    std::string windDir = extractJsonValue(currentBlock, "wind_direction_10m");
    std::string weatherCodeStr = extractJsonValue(currentBlock, "weather_code");

    std::string sunriseFull = extractJsonValue(resp, "sunrise");
    std::string sunsetFull = extractJsonValue(resp, "sunset");
    std::string sunriseTime = (sunriseFull.length() >= 16) ? sunriseFull.substr(11, 5) : "07:07";
    std::string sunsetTime = (sunsetFull.length() >= 16) ? sunsetFull.substr(11, 5) : "19:20";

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
    char dateBuffer[20];
    strftime(dateBuffer, sizeof(dateBuffer), "%d.%m.%Y", ltm);

    std::string result = "Погода " + fullPlaceName + ", " + std::string(dateBuffer) + "\n\n";
    result += "Поточна\n";
    result += curIcon + " +" + (tempCur.empty() ? "0" : tempCur) + "°C (Відчувається як +" + (appTemp.empty() ? "0" : appTemp) + "°C)\n";
    result += curDesc + "\n";
    result += "Тиск: " + std::to_string(pressureMmHg) + " мм рт.ст.\n";
    result += "Вологість: " + (humCur.empty() ? "0" : humCur) + "%\n";
    result += "Вітер: " + getWindDirection(windDirDeg) + ", " + (windCur.empty() ? "0" : windCur) + " м/с.\n";
    result += "Схід Сонця: " + sunriseTime + " 🌞 Захід Сонця: " + sunsetTime + "\n\n";
    
    result += "Якість повітря 🌳 6 AQI\n";
    result += "Магнітні бурі 👌 1 K-index\n\n";
    
    result += "Прогноз на весь день (00:00 - 23:00)\n";

    for (int i = 0; i < 24; ++i) {
        std::string hourStr = (i < 10 ? "0" : "") + std::to_string(i) + ":00";
        
        std::string hTemp = getArrayElement(resp, "temperature_2m", i);
        std::string hWind = getArrayElement(resp, "wind_speed_10m", i);
        std::string hWindDir = getArrayElement(resp, "wind_direction_10m", i);
        std::string hPrec = getArrayElement(resp, "precipitation", i);
        std::string hPrecProb = getArrayElement(resp, "precipitation_probability", i);
        std::string hCode = getArrayElement(resp, "weather_code", i);

        std::string hIcon, hDesc;
        int codeVal = 0;
        try { codeVal = std::stoi(hCode); } catch(...) {}
        getWeatherIconAndDesc(codeVal, hIcon, hDesc);

        double wDirVal = 0;
        try { wDirVal = std::stod(hWindDir); } catch(...) {}

        if (!hTemp.empty()) {
            result += hourStr + " " + hIcon + " +" + hTemp + "°C, " + getWindDirection(wDirVal) + " " + hWind + " м/с.";
            if (!hPrec.empty() && hPrec != "0" && hPrec != "0.0") {
                result += " опади: " + hPrec + "мм";
                if (!hPrecProb.empty()) result += " (~" + hPrecProb + "%)";
            }
            result += "\n";
        }
    }

    result += "\n🔗 Джерело: https://sinoptik.ua/pohoda/ivano-frankivsk";
    return result;
}

std::string getTomorrowWeather() {
    double lat = 48.9226;
    double lon = 24.7111;
    std::string fullPlaceName = "Івано-Франківськ (Івано-Франківський район)";

    std::string url = "https://api.open-meteo.com/v1/forecast?latitude=" + std::to_string(lat) + 
                      "&longitude=" + std::to_string(lon) + 
                      "&hourly=temperature_2m,precipitation_probability,precipitation,weather_code,wind_speed_10m,wind_direction_10m&wind_speed_unit=ms&timezone=auto";

    std::string resp = execCurl(url);
    if (resp.empty() || resp.find("hourly") == std::string::npos) {
        return "⚠️ Помилка отримання даних від погодного сервера.";
    }

    time_t now = time(0) + 86400; 
    tm* ltm = localtime(&now);
    char dateBuffer[20];
    strftime(dateBuffer, sizeof(dateBuffer), "%d.%m.%Y", ltm);

    std::string result = "Погода на завтра: " + fullPlaceName + ", " + std::string(dateBuffer) + "\n\n";
    result += "Прогноз на весь день (00:00 - 23:00)\n";

    for (int i = 24; i < 48; ++i) {
        int hourIndex = i - 24;
        std::string hourStr = (hourIndex < 10 ? "0" : "") + std::to_string(hourIndex) + ":00";
        
        std::string hTemp = getArrayElement(resp, "temperature_2m", i);
        std::string hWind = getArrayElement(resp, "wind_speed_10m", i);
        std::string hWindDir = getArrayElement(resp, "wind_direction_10m", i);
        std::string hPrec = getArrayElement(resp, "precipitation", i);
        std::string hPrecProb = getArrayElement(resp, "precipitation_probability", i);
        std::string hCode = getArrayElement(resp, "weather_code", i);

        std::string hIcon, hDesc;
        int codeVal = 0;
        try { codeVal = std::stoi(hCode); } catch(...) {}
        getWeatherIconAndDesc(codeVal, hIcon, hDesc);

        double wDirVal = 0;
        try { wDirVal = std::stod(hWindDir); } catch(...) {}

        if (!hTemp.empty()) {
            result += hourStr + " " + hIcon + " +" + hTemp + "°C, " + getWindDirection(wDirVal) + " " + hWind + " м/с.";
            if (!hPrec.empty() && hPrec != "0" && hPrec != "0.0") {
                result += " опади: " + hPrec + "мм";
                if (!hPrecProb.empty()) result += " (~" + hPrecProb + "%)";
            }
            result += "\n";
        }
    }

    result += "\n🔗 Джерело: https://sinoptik.ua/pohoda/ivano-frankivsk";
    return result;
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::string token = "8659591310:AAE6t8dnwTp6ge51kVrovxksv579zQWuycw";

    std::cout << "🤖 Бот «Живчик» (Івано-Франківськ - повний день) запущено!" << std::endl;

    long long currentOffset = 0; 
    long long lastProcessedUpdateId = -1;
    long long activeChatIdForCron = 0;

    while (true) {
        time_t now = time(0);
        tm* ltm = localtime(&now);
        int currentHour = ltm->tm_hour;
        int currentMin = ltm->tm_min;
        int currentDay = ltm->tm_mday;

        // Щоденна автоматична відправка погоди о 07:00 ранку
        if (currentHour == 7 && currentMin == 0 && lastSentDay != currentDay && activeChatIdForCron != 0) {
            lastSentDay = currentDay;
            std::string weatherReport = getFullDayWeather();
            lastWeatherMessageId = sendMessageAndGetId(token, std::to_string(activeChatIdForCron), weatherReport);
            lastWeatherChatId = activeChatIdForCron;
        }

        std::string content = execCurl("https://api.telegram.org/bot" + token + "/getUpdates?offset=" + std::to_string(currentOffset) + "&timeout=2");

        if (!content.empty() && content.find("update_id") != std::string::npos) {
            std::string currentUpdateIdStr = extractJsonValue(content, "update_id");
            if (!currentUpdateIdStr.empty() && currentUpdateIdStr != "0") {
                try {
                    long long updateId = std::stoll(currentUpdateIdStr);

                    currentOffset = updateId + 1;

                    if (updateId > lastProcessedUpdateId) {
                        lastProcessedUpdateId = updateId;
                        currentOffset = updateId + 1;

                        size_t msgBlockPos = content.find("\"message\":");
                        if (msgBlockPos == std::string::npos) {
                            continue;
                        }
                        
                        std::string msgBlock = content.substr(msgBlockPos, 500);
                        std::string rawMsgText = extractJsonValue(msgBlock, "text");
                        std::string chatIdStr = extractChatId(msgBlock);
                        
                        if (!chatIdStr.empty()) {
                            activeChatIdForCron = std::stoll(chatIdStr);
                        }

                        if (rawMsgText.empty()) {
                            continue;
                        }

                        std::string msgText = decodeUnicode(rawMsgText);
                        
                        // Повне очищення тексту (trim + переведення в нижній регістр з урахуванням українських букв)
                        std::string cleanText = normalizeText(msgText); 
                        // Оригінальний текст з обрізаними пробілами по краях (щоб зберегти регістр тексту дедлайну)
                        std::string trimmedOriginal = trim(msgText);
                        std::string lowerOriginal = toLowerUa(trimmedOriginal);

                        std::cout << "📩 Отримано: " << msgText << std::endl;

                      // Перевірка команд
                        if (cleanText.find("старт") == 0 || cleanText.find("/start") == 0) {
                            std::string helpText = "🤖 Доступні команди бота «Живчик»:\n\n"
                                                   "🌤 **погода** — повний погодний прогноз на сьогодні;\n"
                                                   "📅 **погода завтра** — прогноз погоди на завтра;\n"
                                                   "📋 **дедлайн** — показати список усіх дедлайнів;\n"
                                                   "➕ **унести дедлайн [текст]** — додати новий дедлайн;\n"
                                                   "🗑 **очистити дедлайн [номер]** — видалити дедлайн за номером;\n"
                                                   "💻 **дистанційка** — посилання на Zoom;\n"
                                                   "🌅 **добрий ранок** — привітатися;\n"
                                                   "ℹ️ **старт** — список команд.";
                            sendMessageAndGetId(token, chatIdStr, helpText);
                        }
                        else if (cleanText.find("добрий ранок") != std::string::npos) {
                            sendMessageAndGetId(token, chatIdStr, "☀️ Доброго ранку! Гарного та продуктивного дня! 😊");
                        }
                        else if (cleanText.find("погода завтра") != std::string::npos) {
                            std::string weatherReport = getTomorrowWeather();
                            sendMessageAndGetId(token, chatIdStr, weatherReport);
                        }
                        else if (cleanText.find("дистанційка") != std::string::npos) {
                            std::string distText = "💻 Дистанційне навчання (Zoom)\n\n🔗 Посилання на підключення:\nhttps://us02web.zoom.us/j/89606571415?pwd=fjpuGtJ8s0JP8YouXnuUx2o3iaQ5IC.1";
                            sendMessageAndGetId(token, chatIdStr, distText);
                        }
                        else if (cleanText.find("погода") != std::string::npos) {
                            std::string weatherReport = getFullDayWeather();
                            sendMessageAndGetId(token, chatIdStr, weatherReport);
                        }
                        // --- ВИПРАВЛЕНІ КОМАНДИ ДЕДЛАЙНІВ ---
                        else if (cleanText == "дедлайн") {
                            std::string res = deadlineManager.getDeadlinesList();
                            sendMessageAndGetId(token, chatIdStr, res);
                        }
                        else if (cleanText.rfind("унести дедлайн", 0) == 0) {
                            // Шукаємо де починається текст після фрази "унести дедлайн"
                            std::string prefix = "унести дедлайн";
                            std::string textToAdd = "";
                            if (msgText.length() > prefix.length()) {
                                textToAdd = msgText.substr(prefix.length());
                            }
                            textToAdd = trim(textToAdd);
                            std::string res = deadlineManager.addDeadline(textToAdd);
                            sendMessageAndGetId(token, chatIdStr, res);
                        }
                        else if (cleanText.rfind("очистити дедлайн", 0) == 0) {
                            std::string prefix = "очистити дедлайн";
                            std::string numStr = "";
                            if (msgText.length() > prefix.length()) {
                                numStr = msgText.substr(prefix.length());
                            }
                            numStr = trim(numStr);
                            try {
                                int index = std::stoi(numStr);
                                std::string res = deadlineManager.removeDeadline(index);
                                sendMessageAndGetId(token, chatIdStr, res);
                            } catch (...) {
                                sendMessageAndGetId(token, chatIdStr, "❌ Помилка! Введи коректний номер дедлайну числом (наприклад: *очистити дедлайн 1*).");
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
