#include <iostream>
#include <string>
#include <fstream>
#include <cstdlib>
#include <thread>
#include <chrono>

#ifdef _WIN32
#include <windows.h>
#else
#include <codecvt>
#include <locale>
#endif

// Кросплатформовий конвертер Wide String у UTF-8
std::string wstringToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return "";
#ifdef _WIN32
    int size_needed = WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), NULL, 0, NULL, NULL);
    std::string strTo(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), &strTo[0], size_needed, NULL, NULL);
    return strTo;
#else
    std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
    return converter.to_bytes(wstr);
#endif
}

// Повноцінне декодування JSON-стрічки та \uXXXX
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

std::string extractUserName(const std::string& json) {
    size_t fromPos = json.find("\"from\":");
    if (fromPos != std::string::npos) {
        std::string fromBlock = json.substr(fromPos, 300);

        std::string fname = extractJsonValue(fromBlock, "first_name");
        if (!fname.empty()) return decodeUnicode(fname);

        std::string uname = extractJsonValue(fromBlock, "username");
        if (!uname.empty()) return decodeUnicode(uname);
    }
    return "Друже";
}

// Надсилання тексту у форматі UTF-8
void sendMessageW(const std::string& token, const std::string& chatId, const std::wstring& text) {
    if (chatId.empty()) return;

    std::string utf8Text = wstringToUtf8(text);

    std::ofstream out("send_msg.txt", std::ios::binary);
    if (out.is_open()) {
        out << utf8Text;
        out.close();
    }

#ifdef _WIN32
    std::string nullDev = "nul";
#else
    std::string nullDev = "/dev/null";
#endif

    std::string cmd = "curl -s -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMessage\" -F \"chat_id=" + chatId +
                      "\" -F \"text=<send_msg.txt\" > " + nullDev;
    system(cmd.c_str());
}

std::string getLatestUpdateId(const std::string& token) {
    std::string fetchCmd = "curl -s \"https://api.telegram.org/bot" + token +
                           "/getUpdates?offset=-1\" > last_msg.json";
    system(fetchCmd.c_str());

    std::ifstream file("last_msg.json");
    if (file.is_open()) {
        std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        file.close();
        return extractJsonValue(content, "update_id");
    }
    return "0";
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::string token = "8659591310:AAFNEhSicRI8NXMVDSzqLMPGOF09ybdk7io";
    std::string lastUpdateId = getLatestUpdateId(token);

    std::cout << "=== Бот Живчик повністю готовий! ===" << std::endl;

    while (true) {
        std::string fetchCmd = "curl -s \"https://api.telegram.org/bot" + token +
                               "/getUpdates?offset=-1\" > last_msg.json";
        system(fetchCmd.c_str());

        std::ifstream file("last_msg.json");
        if (file.is_open()) {
            std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            file.close();

            std::string currentUpdateId = extractJsonValue(content, "update_id");

            if (!currentUpdateId.empty() && currentUpdateId != lastUpdateId && currentUpdateId != "0") {
                lastUpdateId = currentUpdateId;

                std::string rawMsgText = extractJsonValue(content, "text");
                std::string chatId = extractChatId(content);
                std::string userName = extractUserName(content);

                std::string msgText = decodeUnicode(rawMsgText);

                std::cout << "Отримано від [" << userName << "]: " << msgText << std::endl;

                bool isCommands = (msgText.find("команди") != std::string::npos) ||
                                  (msgText.find("Команди") != std::string::npos) ||
                                  (msgText.find("/help") != std::string::npos) ||
                                  (msgText.find("help") != std::string::npos);

                bool isSchedule = (msgText.find("розклад") != std::string::npos) ||
                                  (msgText.find("Розклад") != std::string::npos) ||
                                  (msgText.find("/schedule") != std::string::npos);

                bool isMorning = (msgText.find("ранок") != std::string::npos) ||
                                 (msgText.find("Ранок") != std::string::npos);

                bool isIntro = (msgText.find("представ") != std::string::npos) ||
                               (msgText.find("Представ") != std::string::npos);

                bool isSlava = (msgText.find("Слава") != std::string::npos) ||
                               (msgText.find("слава") != std::string::npos);

                bool isGreeting = (msgText.find("Живчик") != std::string::npos) ||
                                  (msgText.find("живчик") != std::string::npos) ||
                                  (msgText.find("Привіт") != std::string::npos) ||
                                  (msgText.find("привіт") != std::string::npos) ||
                                  (msgText.find("/start") != std::string::npos);

                if (isCommands) {
                    std::wstring helpMsg =
                        L"Я можу виконувати такі команди:\n\n"
                        L"1. 🌅 Добрий ранок \x2014 бот вітається у відповідь\n"
                        L"2. 🤖 Представся \x2014 бот розповідає про себе\n"
                        L"3. 🇺🇦 Слава Україні \x2014 бот відповідає: \x201CГероям Слава!\x201D\n"
                        L"4. 📱 Розклад \x2014 бот надсилає посилання на розклад ПНУ\n"
                        L"5. 📜 Команди \x2014 показує цей список";
                    sendMessageW(token, chatId, helpMsg);
                }
                else if (isSchedule) {
                    sendMessageW(token, chatId, L"📱 Розклад занять: https://asu-srv.pnu.edu.ua/cgi-bin/timetable.cgi?n=700");
                }
                else if (isMorning) {
                    sendMessageW(token, chatId, L"Добрий ранок! Бажаю вдалого дня!");
                }
                else if (isIntro) {
                    sendMessageW(token, chatId, L"Привіт! Я ваш телеграм-бот, створений на C++!");
                }
                else if (isSlava) {
                    sendMessageW(token, chatId, L"Героям Слава!");
                }
                else if (isGreeting) {
                    sendMessageW(token, chatId, L"Привіт! 👋");
                }
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }

    return 0;
}
    return 0;
}
