# Как запустить (один раз)

1. На github.com нажми **New repository**, назови например `rep-counter`, поставь **Public**, создай.
2. Нажми **uploading an existing file** и перетащи ВСЁ содержимое распакованной папки,
   включая папку `.github` (она скрытая, на Mac покажи скрытые файлы: Cmd+Shift+.).
   Нажми **Commit changes**.
   Если `.github` не загрузилась: **Add file → Create new file**, имя `.github/workflows/build.yml`,
   вставь туда содержимое файла build.yml.
3. **Settings → Pages → Source: GitHub Actions**.
4. Вкладка **Actions**: подожди 3-5 минут, пока сборка станет зелёной.
5. Сайт будет по адресу `https://ТВОЙ_НИК.github.io/rep-counter/`. Открой в Chrome или Edge, подключи стик, жми «Прошить стик».

Если сборка красная: открой её, скопируй текст ошибки и пришли мне.
