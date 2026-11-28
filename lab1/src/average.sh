#!/bin/bash

if [ "$#" -eq 0 ]; then
    echo "Ошибка: передайте числа как аргументы"
    exit 1
fi

count=$#
sum=0

for number in "$@"; do
    sum=$((sum + number))
done

average=$(awk -v sum="$sum" -v count="$count" 'BEGIN { printf "%.6f", sum / count }')

echo "Количество: $count"
echo "Среднее арифметическое: $average"