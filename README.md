# Бот «Живчик»

Telegram-бот на C++: погода (Івано-Франківськ) на сьогодні/завтра, щоденна розсилка о 07:00, посилання на Zoom.

## Змінні середовища

| Змінна | Призначення |
|---|---|
| `TG_BOT_TOKEN` | токен від @BotFather (обов'язково, зберігати як секрет) |
| `ZOOM_LINK` | посилання на Zoom (необов'язково) |
| `ALLOWED_CHATS` | дозволені chat_id через кому (необов'язково) |
| `DATA_DIR` | папка тому для `active_chat.txt`, напр. `/data` |
| `TZ` | часовий пояс, вже `Europe/Kyiv` в Dockerfile |

## Локально (Windows / Code::Blocks)
Поклади `token.txt` (і за бажанням `zoom.txt`) поруч з exe. Кодування UTF-8.

## Docker
```
docker build -t zhyvchyk-bot .
docker run --rm -e TG_BOT_TOKEN=... -e ZOOM_LINK=... zhyvchyk-bot
```
