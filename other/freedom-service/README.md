# Сайт FreedomClient

- **Страница** лежит на GitHub Pages: `page.html` (как `index.html`) → https://freedomclient.github.io
- **API** (аккаунты, лидерборд, титулы, присутствие) работает на Cloudflare Worker `freedom-client.snngsneg.workers.dev`,
  в той же базе D1 (`DB`). Старые эндпоинты клиента (`/v1/presence`, `/v1/servers`, `/v1/eyes`) работают как раньше.
- **Письма** уходят с freedomclient.noreply@gmail.com через сам Gmail.
- **Лидерборд** считается по игровому нику из регистрации. Часы в клиенте считаются уже сейчас, для всех
  игроков FreedomClient (даже со старой версией клиента), и достаются аккаунту, когда ник регистрируют.
  Сейвы, аледы и забеги начнут приходить с версией клиента из шага 4.
- **Ключ** необязателен: он защищает ник, если под ним играет кто-то чужой. С ключом считается только клиент, где он вставлен.

## Шаг 1. Пароль приложения Gmail (2 минуты)

1. Зайди в freedomclient.noreply@gmail.com.
2. https://myaccount.google.com/security → включи «Двухэтапная аутентификация» (без неё пароли приложений не создать).
3. https://myaccount.google.com/apppasswords → название `FreedomClient` → «Создать».
4. Google покажет пароль из 16 букв. Скопируй его. Никуда не отправляй, он нужен только в шаге 2.

## Шаг 2. Обновить Worker в Cloudflare

1. dash.cloudflare.com → Workers & Pages → `freedom-client` → **Edit code**.
2. Удали весь старый код, вставь весь `dist/worker.js` → **Deploy**.
3. Вкладка **Settings → Variables and Secrets → Add**, добавь четыре штуки:

| Имя | Тип | Значение |
|---|---|---|
| `GMAIL_USER` | Text | `freedomclient.noreply@gmail.com` |
| `GMAIL_APP_PASSWORD` | **Secret** | пароль из шага 1 (пробелы можно оставить) |
| `SITE_URL` | Text | `https://freedomclient.github.io` |
| `MAIL_FROM_NAME` | Text | `FreedomClient` |

4. **Deploy** ещё раз, если Cloudflare попросит. База и таблицы создадутся сами.

## Шаг 3. Сайт на GitHub Pages

1. github.com → **New repository** → в организации `freedomclient` репозиторий с именем ровно `freedomclient.github.io`, Public → Create.
2. **Add file → Upload files** → перетащи `page.html`, переименованный в `index.html` → Commit.
3. **Settings → Pages** → Source: *Deploy from a branch*, Branch: `main`, папка `/ (root)` → Save.
4. Через минуту сайт открывается на https://freedomclient.github.io

## Шаг 4. Клиент

Изменения клиента в этом же коммите, нужно собрать и выпустить новую версию.
Клиент начинает отправлять свою статистику (сейвы, аледы, забеги, фризы) вместе с обычным сигналом присутствия,
и появляется необязательное поле «Ключ защиты ника» в Титулах (настройка `fc_account_key`).

## Проверка

Зарегистрируйся на сайте своей почтой. Если письмо не пришло (и в «Спаме» нет), открой в Cloudflare
`freedom-client` → **Logs** (Live): там будет строка `mail failed: ...` с причиной. Обычно это неверный пароль приложения.

Gmail отправляет до ~500 писем в день, для регистраций этого хватит.

## Для разработки

- Код: `worker.js` (API) и `page.html` (страница). После правок: `node build.mjs` → новый `dist/worker.js`,
  и скопировать `page.html` в репозиторий сайта как `index.html`.
- Адрес API для страницы задан в `<meta name="api">` в начале `page.html`.
- Локально: `npx wrangler dev` с файлом `.dev.vars`, где `DEV_MAIL=1` (письма не отправляются, ссылка приходит в ответе).
- Через wrangler вместо панели: впиши `database_id` в `wrangler.toml`, `npx wrangler secret put GMAIL_APP_PASSWORD`, `npx wrangler deploy`.

## Защита от накрутки

Статистика считается в клиенте, поэтому сервер её ограничивает: при первой привязке берёт не больше
3000 сейвов / 1000 аледов / 5000 забегов, дальше растёт не быстрее 0,5 сейва, 0,2 аледа и 0,05 забега
в секунду игры. Числа в `GROWTH` и `IMPORT_MAX` в `worker.js`.
