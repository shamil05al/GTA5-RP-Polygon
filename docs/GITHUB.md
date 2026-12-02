# Правила работы с репозиторием

## Первый коммит

Git установится вместе с тулчейном. После этого:

```powershell
cd C:\GTA5MP
git init
git branch -M main
git add .
git commit -m "[Phase0.1] shared: protocol, quantize, codec, snapshot ring, state bags + tests"
```

## Создание репозитория на GitHub

1. Открыть https://github.com/new
2. Имя: `gta5mp` (или своё)
3. **Private** — рекомендую: проект содержит код мода для GTA V, публичный репозиторий привлечёт лишнее внимание.
4. Не добавлять README, .gitignore и лицензию — они уже есть.
5. Скопировать URL вида `https://github.com/<user>/<repo>.git`

Затем:

```powershell
cd C:\GTA5MP
git remote add origin https://github.com/<user>/<repo>.git
git push -u origin main
```

При первом push Git попросит логин. Вместо пароля нужен
**Personal Access Token** (Settings → Developer settings → Tokens → Generate new token,
права `repo`).

## Сообщения коммитов

По спеке (§7.4) — с префиксом фазы и шага:

```
[Phase0.1] shared: базовые типы и протокол
[Phase0.3] quantize: квантование позиции, тест ZT10
[Phase1.3] server: entity registry с generation
[Phase2.6] client: entity map и очередь спавна
```

## Что не коммитим

`build/`, `vcpkg_installed/`, `*.log`, `vendor/**/*.dll` — см. `.gitignore`.
Сторонние SDK кладутся в `vendor/`, но их бинарники в репозиторий не попадают.

## Ветки

- `main` — рабочее состояние, каждый коммит собирается.
- `phase/N` — крупная работа по фазе, вливается в `main` после прохождения тестов.
