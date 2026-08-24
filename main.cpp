#include <iostream>
#include <string>
#include <stdexcept>
#include <algorithm>
#include <fstream>
#include <cstdlib>
#include <thread>
#include <chrono>

#ifdef _WIN32
#include <windows.h>
#endif

// Обрізання зайвих пробілів та спецсимволів
std::string trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\n\r\"'");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\n\r\"'");
    return str.substr(first, (last - first + 1));
}

// Переведення у нижній регістр
std::string toLower(std::string str) {
    std::transform(str.begin(), str.end(), str.begin(), ::tolower);
    return str;
}

// Декодування \uXXXX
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

// Універсальний пошук значення за ключем у заданій ділянці JSON
std::string extractValue(const std::string& json, const std::string& key) {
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
            if ((json[endPos] == '"' || json[endPos] == ',' || json[endPos] == '}' || json[endPos] == ']') && !escaped) {
                break;
            }
            escaped = false;
        }
        endPos++;
    }

    if (endPos == std::string::npos) return "";
    return json.substr(startPos, endPos - startPos);
}

void sendMessage(const std::string& token, const std::string& chatId, const std::string& text) {
    if (chatId.empty()) return;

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

    std::string cmd = "curl -s -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMessage\" -F \"chat_id=" + chatId +
                      "\" -F \"text=<send_msg.txt\" > " + nullDev;
    system(cmd.c_str());
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::string token = "8659591310:AAE6t8dnwTp6ge51kVrovxksv579zQWuycw";
    long long currentOffset = 0;

    std::cout << "=== Бот Живчик успішно запущено! ===" << std::endl;

    while (true) {
        std::string fetchCmd = "curl -s \"https://api.telegram.org/bot" + token +
                               "/getUpdates?offset=" + std::to_string(currentOffset) + "&timeout=5\" > last_msg.json";
        system(fetchCmd.c_str());

        std::ifstream file("last_msg.json");
        if (file.is_open()) {
            std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            file.close();

            size_t updatePos = content.find("\"update_id\":");
            if (updatePos != std::string::npos) {
                // Витягуємо точний блок конкретного оновлення
                std::string updateBlock = content.substr(updatePos, 1500);

                std::string updateIdStr = extractValue(updateBlock, "update_id");
                if (!updateIdStr.empty()) {
                    try {
                        long long updateId = std::stoll(updateIdStr);
                        currentOffset = updateId + 1; // Одразу підтверджуємо отримання у Telegram

                        std::string rawMsgText = extractValue(updateBlock, "text");

                        // Шукаємо chat_id конкретно всередині "chat":{...}
                        std::string chatId = "";
                        size_t chatPos = updateBlock.find("\"chat\":");
                        if (chatPos != std::string::npos) {
                            std::string chatSub = updateBlock.substr(chatPos, 200);
                            chatId = extractValue(chatSub, "id");
                        }

                        if (!chatId.empty() && !rawMsgText.empty()) {
                            std::string msgText = decodeUnicode(rawMsgText);
                            std::string cleanText = toLower(trim(msgText));

                            std::cout << "Отримано (" << chatId << "): " << cleanText << std::endl;

                            bool isCommands = (cleanText.find("команди") != std::string::npos) ||
                                              (cleanText.find("/help") != std::string::npos) ||
                                              (cleanText == "help");

                            bool isSchedule = (cleanText.find("розклад") != std::string::npos) ||
                                              (cleanText.find("/schedule") != std::string::npos);

                            bool isMorning  = (cleanText.find("ранок") != std::string::npos);

                            bool isIntro    = (cleanText.find("представ") != std::string::npos) ||
                                              (cleanText.find("хто ти") != std::string::npos);

                            bool isSlava    = (cleanText.find("слава") != std::string::npos);

                            bool isGreeting = (cleanText.find("привіт") != std::string::npos) ||
                                              (cleanText.find("живчик") != std::string::npos) ||
                                              (cleanText.find("/start") != std::string::npos);

                            if (isCommands) {
                                std::string helpMsg =
                                    "Я можу виконувати такі команди:\n\n"
                                    "1. 🌅 Добрий ранок — бот вітається у відповідь\n"
                                    "2. 🤖 Представся — бот розповідає про себе\n"
                                    "3. 🇺🇦 Слава Україні — бот відповідає: \"Героям Слава!\"\n"
                                    "4. 📱 Розклад — бот надсилає посилання на розклад ПНУ\n"
                                    "5. 📜 Команди — показує цей список";
                                sendMessage(token, chatId, helpMsg);
                            }
                            else if (isSchedule) {
                                sendMessage(token, chatId, "📱 Розклад занять: https://asu-srv.pnu.edu.ua/cgi-bin/timetable.cgi?n=700");
                            }
                            else if (isMorning) {
                                sendMessage(token, chatId, "Добрий ранок! Бажаю вдалого дня!");
                            }
                            else if (isIntro) {
                                sendMessage(token, chatId, "Привіт! Я ваш телеграм-бот, створений на C++!");
                            }
                            else if (isSlava) {
                                sendMessage(token, chatId, "Героям Слава!");
                            }
                            else if (isGreeting) {
                                sendMessage(token, chatId, "Привіт! 👋");
                            }
                        }
                    } catch (...) {}
                }
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }

    return 0;
}
