SHELL := cmd.exe

# ============================================================================
#  Компилятор и флаги
# ============================================================================
CC       := gcc
CFLAGS   := -Wall -Wextra -Wshadow -Wpedantic -g -O2 -MMD -MP
CFLAGS   += -Iinclude
CFLAGS   += -Iinclude/common -Iinclude/diff -Iinclude/ds -Iinclude/ds/tree
LDFLAGS  := -O2
LDLIBS   := -lm

# ============================================================================
#  Директории
# ============================================================================
SRC_DIR   := src
INC_DIR   := include
OBJ_DIR   := obj
LOGS_DIR  := logs
DOT_DIR   := $(LOGS_DIR)\dot
PNG_DIR   := $(LOGS_DIR)\png
TXT_DIR   := $(LOGS_DIR)\txt
HTML_DIR  := $(LOGS_DIR)\html
DATA_DIR  := Differentiator_database

# ============================================================================
#  Поиск исходников (рекурсивно по всем поддиректориям src/)
# ============================================================================
SRCS := $(wildcard $(SRC_DIR)/*.c) \
        $(wildcard $(SRC_DIR)/common/*.c) \
        $(wildcard $(SRC_DIR)/diff/*.c) \
        $(wildcard $(SRC_DIR)/ds/*.c) \
        $(wildcard $(SRC_DIR)/ds/tree/*.c)

# Объектные файлы
OBJS := $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SRCS))
DEPS := $(OBJS:.o=.d)

# ============================================================================
#  Итоговый бинарник
# ============================================================================
TARGET := $(OBJ_DIR)\Differentiator.exe

# ============================================================================
#  Цели
# ============================================================================
.PHONY: all run clean dirs help

all: dirs $(TARGET)

# Создание всех нужных директорий
# Префикс говорит make игнорировать ошибку если директория уже существует
dirs:
	-@if not exist $(OBJ_DIR) mkdir $(OBJ_DIR)
	-@if not exist $(OBJ_DIR)\common mkdir $(OBJ_DIR)\common
	-@if not exist $(OBJ_DIR)\diff mkdir $(OBJ_DIR)\diff
	-@if not exist $(OBJ_DIR)\ds mkdir $(OBJ_DIR)\ds
	-@if not exist $(OBJ_DIR)\ds\tree mkdir $(OBJ_DIR)\ds\tree
	-@if not exist $(LOGS_DIR) mkdir $(LOGS_DIR)
	-@if not exist $(LOGS_DIR)\dot mkdir $(LOGS_DIR)\dot
	-@if not exist $(LOGS_DIR)\svg mkdir $(LOGS_DIR)\svg
	-@if not exist  $(LOGS_DIR)\txt mkdir $(LOGS_DIR)\txt
	-@if not exist $(LOGS_DIR)\html mkdir $(LOGS_DIR)\html
	-@if not exist $(LOGS_DIR)\svg mkdir $(LOGS_DIR)\svg

# ============================================================================
#  Линковка
# ============================================================================
$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

# ============================================================================
#  Компиляция
#  Префикс перед mkdir игнорирует ошибку директория уже существует
# ============================================================================
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	-@mkdir $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# ============================================================================
#  Запуск
# ============================================================================
run: all
	$(TARGET)

# ============================================================================
#  Очистка
# ============================================================================
clean:
	-rmdir /S /Q $(OBJ_DIR)
	-rmdir /S /Q $(LOGS_DIR)
	-del errors.log 2>nul

# ============================================================================
#  Автоматические зависимости
# ============================================================================
-include $(DEPS)

# ============================================================================
#  Справка
# ============================================================================
help:
	@echo Доступные цели:
	@echo   mingw32-make          - собрать проект
	@echo   mingw32-make run      - собрать и запустить
	@echo   mingw32-make clean    - удалить obj и logs
	@echo   mingw32-make help     - показать эту справку