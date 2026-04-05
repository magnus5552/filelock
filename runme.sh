#!/bin/bash

mkdir -p test

gcc -o test/filelock filelock.c

pushd test

rm -f shared_file shared_file.lck stats.txt

touch shared_file

TIME_SECONDS=300

PIDS=""
for i in {1..10}; do
    ./filelock shared_file stats.txt &
    PIDS="$PIDS $!"
done

echo "Запущено 10 процессов с PID:$PIDS"
echo "Ждем $TIME_SECONDS секунд..."

sleep $TIME_SECONDS

echo "Отправка SIGINT процессам..."
for pid in $PIDS; do
    if kill -0 $pid 2>/dev/null; then
        kill -INT $pid
    fi
done

sleep 2

for pid in $PIDS; do
    if kill -0 $pid 2>/dev/null; then
        echo "Процесс $pid все еще работает, отправляем SIGKILL"
        kill -9 $pid
    fi
done

echo ""
echo "=== Результаты теста ==="
echo ""

echo "Содержимое файла статистики успешных блокировок (stats.txt):"
if [ -f stats.txt ]; then
    cat stats.txt
    echo ""
    echo "Количество строк в файле статистики: $(wc -l < stats.txt)"
else
    echo "Файл статистики не создан!"
fi

echo ""
echo "Проверка отсутствия lck файла:"
if [ -f shared_file.lck ]; then
    echo "ОШИБКА: Файл блокировки shared_file.lck все еще существует!"
else
    echo "OK: Файл блокировки удален"
fi

if [ -f stats.txt ]; then
    LINES=$(wc -l < stats.txt)
    if [ "$LINES" -eq 10 ]; then
        echo "OK: В файле статистики ровно 10 строк"
    else
        echo "ОШИБКА: В файле статистики $LINES строк вместо 10!"
    fi
fi

popd