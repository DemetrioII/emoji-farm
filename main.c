#include <ncursesw/curses.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/time.h>
#include <locale.h>

#define WIDTH 50
#define HEIGHT 20
#define MAX_PLANTS 20
#define MAX_ANIMALS 10

// POSIX-совместимые структуры данных
typedef struct {
    int x, y;
    int growth;
    int type;
    int harvested;
	int ticks_elapsed;
	int ticks_to_grow;
	int rarity;
} Plant;

typedef struct {
    int x, y;
    int direction;
    int type;
    int hunger;
    int product;
	int sell_price;
} Animal;

typedef struct {
    int seeds[3];
    int products[3];
    int money;
    int day;
} Inventory;

// Глобальные переменные
Plant plants[MAX_PLANTS];
Animal animals[MAX_ANIMALS];
Inventory inventory = {{5, 3, 2}, {0, 0, 0}, 100, 1};
int plant_count = 0;
int animal_count = 0;
int player_x = 10;
int player_y = 10;
int selected_tool = 0;
int selected_item = 0;
int game_time = 0;
int running = 1;

#define MAX_STAGES 4
#define PLANT_TYPES 3

static const wchar_t *plant_stages[PLANT_TYPES][MAX_STAGES] = {
	{ L"🌱", L"🌿", L"🌳", L"" }, // type 0 (3 стадии)
    { L"🌱", L"🌾", L"🌾", L"" }, // type 1
    { L"🌱", L"🌳", L"🌲", L"" }  // type 2
};

static const int stages_per_type[PLANT_TYPES] = { 3, 3, 3 };

typedef enum { WEATHER_SUNNY = 0, WEATHER_RAINY, WEATHER_CLOUDY } Weather;

static Weather current_weather() {
	int w = inventory.day % 3;
	return (Weather)w;
}

const char *plant_emojis[] = {"🌱", "🌾", "🌳"};
const char *animal_emojis[] = {"🐔", "🐄", "🐑"};
const char *product_emojis[] = {"🥚", "🥛", "🧶"};
const char *tool_emojis[] = {"🪴", "🧺", "🥕"};

// POSIX обработчик сигналов
void signal_handler(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
        running = 0;
    }
}

// POSIX функция для микросекундных задержек
void microsleep(long microseconds) {
    usleep(microseconds); // POSIX стандарт
}

// POSIX-совместимая инициализация случайных чисел
void init_random() {
    struct timeval tv;
    gettimeofday(&tv, NULL); // POSIX функция
    srand(tv.tv_sec ^ tv.tv_usec);
}

// Инициализация игры с POSIX-функциями
void init_game() {
    init_random();
    
    // POSIX-совместимая инициализация структур
    plants[0] = (Plant){5, 5, 1, 0, 0, 0, 0};
    plants[1] = (Plant){8, 5, 0, 1, 0, 0, 0};

	for (int i = 0; i < 2; ++i) {
		plants[i].ticks_elapsed = 0;
		plants[i].ticks_to_grow = 3 + (rand() % 3); // 3..5 тиков для перехода
		plants[i].rarity = (rand() % 100) < 10 ? 1 : 0; // 10% шанс быть редким
	}
    plant_count = 2;
    
    animals[0] = (Animal){15, 5, 1, 0, 0, 0, 20};
    animals[1] = (Animal){18, 8, -1, 1, 0, 0, 50};
    animal_count = 2;
}

void sell_animal(int index) {
	if (index < 0 || index >= animal_count) return;

	Animal *a = &animals[index];

	int price = a->sell_price;
	if (a->hunger > 6) price /= 2; 

	inventory.money += price;

	for (int i = index; i < animal_count - 1; ++i) {
		animals[i] = animals[i + 1];
	}

	animal_count--;

	mvprintw(HEIGHT + 12, 0,  "Вы продали %s за %d💰    ", animal_emojis[a->type], price);
}

// Возвращает 1 если растение перешло на следующую стадию
int try_grow_plant(Plant *p) {
    if (p->harvested) return 0;
    int max_stage = stages_per_type[p->type];
    if (p->growth >= max_stage - 1) return 0; // уже на финальной стадии

    p->ticks_elapsed++;

    // если ещё не набрали минимальные тики — не растём
    if (p->ticks_elapsed < p->ticks_to_grow) return 0;

    // базовый шанс в процентах
    int chance = 30; // 30% базовый
    // погода даёт бонус
    Weather w = current_weather();
    if (w == WEATHER_SUNNY) chance += 25;
    else if (w == WEATHER_RAINY) chance += 10;

    // редкость уменьшает шанс роста (редкие растут медленнее)
    chance -= p->rarity * 8;

    // минимальная гарантия: если тиков много — увеличиваем шансы
    if (p->ticks_elapsed >= p->ticks_to_grow * 3) chance = 100;

    int roll = rand() % 100;
    if (roll < chance) {
        p->growth++;
        p->ticks_elapsed = 0;
        // настройка следующего порога (делаем чуть более долгим)
        p->ticks_to_grow = 2 + (rand() % 4); // 2..5
        return 1;
    } else {
        // если не вырос — оставляем ticks_elapsed, шанс накопится
        return 0;
    }
}

// POSIX-совместимая функция проверки границ
int is_within_bounds(int x, int y) {
    return x > 0 && x < WIDTH - 1 && y > 0 && y < HEIGHT - 1;
}

// Функция рисования с POSIX-совместимым кодом
void draw_interface() {
	setlocale(LC_ALL, "");

    // clear();
	
	werase(stdscr);
    
    // Заголовок
    attron(A_BOLD | COLOR_PAIR(1));
    mvprintw(0, 0, "🏠 ЭМОДЗИ-ФЕРМА (POSIX) 🏠");
    mvprintw(0, WIDTH - 15, "День: %d", inventory.day);
    attroff(A_BOLD | COLOR_PAIR(1));
    
    // Рамка игрового поля (POSIX-совместимые символы)
    attron(COLOR_PAIR(2));
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            if (x == 0 || x == WIDTH - 1 || y == 0 || y == HEIGHT - 1) {
                mvprintw(y + 2, x, "#");
            }
        }
    }
    attroff(COLOR_PAIR(2));
    
    // Растения
    for (int i = 0; i < plant_count; i++) {
        if (!plants[i].harvested && is_within_bounds(plants[i].x, plants[i].y)) {
            int display_y = plants[i].y + 2;
			// используем wide-печать
			if (plants[i].growth >= stages_per_type[plants[i].type] - 1) {
				mvaddwstr(display_y, plants[i].x, plant_stages[plants[i].type][plants[i].growth]);
			} else {
				// если в ранней стадии — рисуем маленький символ
				attron(COLOR_PAIR(3));
				mvaddch(display_y, plants[i].x, '.');
				attroff(COLOR_PAIR(3));
			}
        }
    }
    
    // Животные
    for (int i = 0; i < animal_count; i++) {
        if (is_within_bounds(animals[i].x, animals[i].y)) {
            int display_y = animals[i].y + 2;
            mvprintw(display_y, animals[i].x, animal_emojis[animals[i].type]);
			if (animals[i].hunger < 3)      mvprintw(animals[i].y, animals[i].x+1, "🟢");
			else if (animals[i].hunger < 6) mvprintw(animals[i].y, animals[i].x+1, "🟡");
			else                            mvprintw(animals[i].y, animals[i].x+1, "🔴");
        }
    }
    
    // Игрок
    attron(A_BOLD | COLOR_PAIR(4));
    mvprintw(player_y + 2, player_x, "👨‍🌾");
    attroff(A_BOLD | COLOR_PAIR(4));
    
    // POSIX-совместимый UI
    attron(COLOR_PAIR(5));
    mvprintw(HEIGHT + 3, 0, "Инструменты: [%s] Посадка [%s] Сбор [%s] Кормление [%s] Продажа", 
             selected_tool == 0 ? "X" : " ",
             selected_tool == 1 ? "X" : " ", 
             selected_tool == 2 ? "X" : " ",
			 selected_tool == 3 ? "X" : " ");
    attroff(COLOR_PAIR(5));
    
    // Инвентарь
    attron(COLOR_PAIR(6));
    mvprintw(HEIGHT + 5, 0, "Семена: M🌱%d П🌾%d Д🌳%d", 
             inventory.seeds[0], inventory.seeds[1], inventory.seeds[2]);
    mvprintw(HEIGHT + 6, 0, "Продукты: Я🥚%d М🥛%d Ш🧶%d", 
             inventory.products[0], inventory.products[1], inventory.products[2]);
    mvprintw(HEIGHT + 7, 0, "Деньги: 💰%d", inventory.money);
    attroff(COLOR_PAIR(6));
    
    // POSIX-совместимые подсказки
    attron(COLOR_PAIR(7));
    mvprintw(HEIGHT + 9, 0, "Управление: Стрелки-движение TAB-инструмент SPACE-действие");
    mvprintw(HEIGHT + 10, 0, "Q-выход M-магазин T-день SIGINT(Ctrl+C)-экстренный выход");
    attroff(COLOR_PAIR(7));
    
    refresh();
	wnoutrefresh(stdscr);
	doupdate();
}

// POSIX-совместимое окно магазина (исправление: используем wgetch и keypad для окна)
void show_shop() {
    int win_h = 15, win_w = 40, win_y = 5, win_x = 5;
    WINDOW *shop_win = newwin(win_h, win_w, win_y, win_x);
    if (!shop_win) return;
    wbkgd(shop_win, COLOR_PAIR(5));
    box(shop_win, 0, 0);

    keypad(shop_win, TRUE);     // <-- важно
    wtimeout(shop_win, -1);     // блокирующий ввод для магазина (можно менять)

    mvwprintw(shop_win, 1, 2, "🏪 МАГАЗИН (POSIX) 🏪");
    mvwprintw(shop_win, 3, 2, "💰 Баланс: %d", inventory.money);
    mvwprintw(shop_win, 5, 2, "1. Семена моркови 🌱 - 5💰");
    mvwprintw(shop_win, 6, 2, "2. Семена пшеницы 🌾 - 8💰");
    mvwprintw(shop_win, 7, 2, "3. Саженец дерева 🌳 - 15💰");
    mvwprintw(shop_win, 8, 2, "4. Курица 🐔 - 30💰");
    mvwprintw(shop_win, 9, 2, "5. Корова 🐄 - 100💰");
    mvwprintw(shop_win, 10, 2, "6. Овца 🐑 - 80💰");
    mvwprintw(shop_win, 12, 2, "ESC - выход из магазина");

    wrefresh(shop_win);

    int ch;
    while ((ch = wgetch(shop_win)) != 27) { // <-- wgetch, а не getch
        switch(ch) {
            case '1':
                if (inventory.money >= 5) {
                    inventory.seeds[0]++;
                    inventory.money -= 5;
                }
                break;
            case '2':
                if (inventory.money >= 8) {
                    inventory.seeds[1]++;
                    inventory.money -= 8;
                }
                break;
            case '3':
                if (inventory.money >= 15) {
                    inventory.seeds[2]++;
                    inventory.money -= 15;
                }
                break;
            case '4':
                if (inventory.money >= 30 && animal_count < MAX_ANIMALS) {
                    animals[animal_count++] = (Animal){
                        rand() % (WIDTH - 4) + 2,
                        rand() % (HEIGHT - 4) + 2,
                        1, 0, 0, 0
                    };
                    inventory.money -= 30;
                }
                break;
            case '5':
                if (inventory.money >= 100 && animal_count < MAX_ANIMALS) {
                    animals[animal_count++] = (Animal){
                        rand() % (WIDTH - 4) + 2,
                        rand() % (HEIGHT - 4) + 2,
                        -1, 1, 0, 0
                    };
                    inventory.money -= 100;
                }
                break;
            case '6':
                if (inventory.money >= 80 && animal_count < MAX_ANIMALS) {
                    animals[animal_count++] = (Animal){
                        rand() % (WIDTH - 4) + 2,
                        rand() % (HEIGHT - 4) + 2,
                        1, 2, 0, 0
                    };
                    inventory.money -= 80;
                }
                break;
            default:
                break;
        }

        mvwprintw(shop_win, 3, 2, "💰 Баланс: %d  ", inventory.money); // стираем остатки
        wrefresh(shop_win);
    }

    // Убираем окно магазина
    delwin(shop_win);
    touchwin(stdscr);
    refresh();
}

// POSIX-совместимое действие игрока
void player_action() {
    if (!is_within_bounds(player_x, player_y)) return;
    
    switch(selected_tool) {
        case 0: // Посадка
            if (inventory.seeds[selected_item] > 0 && plant_count < MAX_PLANTS) {
                int can_plant = 1;
                for (int i = 0; i < plant_count; i++) {
                    if (plants[i].x == player_x && plants[i].y == player_y && 
                        !plants[i].harvested) {
                        can_plant = 0;
                        break;
                    }
                }
                
                if (can_plant) {
                    plants[plant_count] = (Plant){player_x, player_y, 0, selected_item, 0};
                    plant_count++;
                    inventory.seeds[selected_item]--;
                }
            }
            break;
            
        case 1: // Сбор
            for (int i = 0; i < plant_count; i++) {
                if (plants[i].x == player_x && plants[i].y == player_y && 
                    !plants[i].harvested && plants[i].growth >= 3) {
                    plants[i].harvested = 1;
                    inventory.money += (plants[i].type + 1) * 10;
                    if (rand() % 100 < 30) {
                        inventory.seeds[plants[i].type]++;
                    }
                }
            }
            break;

		case 2: // Кормление
			for (int i = 0; i < animal_count; ++i) {
				if (animals[i].x == player_x &&
					animals[i].y == player_y) {
					animals[i].hunger = 0;
					animals[i].product++;
				}
			}
			break;

		case 3: // Продажа 
			for (int i = 0; i < animal_count; ++i) {
				if (animals[i].x == player_x &&
					animals[i].y == player_y) {
					sell_animal(i);
					break;
				}
			}

    }
}

// POSIX-совместимое обновление мира
void update_world() {
    game_time++;
    
    // Рост растений
    // Рост растений — вызываем try_grow_plant для каждого растения
    if ((game_time % 2) == 0) { // более частые тики, внутри алгоритм учитывает ticks_to_grow
        for (int i = 0; i < plant_count; i++) {
            if (!plants[i].harvested) {
                try_grow_plant(&plants[i]);
            }
        }
    }
    
    // Движение животных (POSIX-совместимая логика)
    if ((game_time % 5) == 0) {
        for (int i = 0; i < animal_count; i++) {
            int new_x = animals[i].x + animals[i].direction;
            if (is_within_bounds(new_x, animals[i].y)) {
                animals[i].x = new_x;
            } else {
                animals[i].direction *= -1;
            }
            
            animals[i].hunger++;
            
            if (animals[i].hunger < 3 && (game_time % 20) == 0) {
                animals[i].product++;
            }
        }
    }
    
    // Смена дня (POSIX-совместимый таймер)
    if (game_time >= 100) {
        game_time = 0;
        inventory.day++;
        
        for (int i = 0; i < 3; i++) {
            inventory.money += inventory.products[i] * (i + 1) * 8;
            inventory.products[i] = 0;
        }
    }
}

int main() {
	setlocale(LC_ALL, "");

    // POSIX настройка обработчиков сигналов
    struct sigaction sa;
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    
    // POSIX-совместимая инициализация ncurses
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    timeout(100);
    
    // Цвета
    start_color();
    init_pair(1, COLOR_CYAN, COLOR_BLACK);
    init_pair(2, COLOR_GREEN, COLOR_BLACK);
    init_pair(3, COLOR_YELLOW, COLOR_BLACK);
    init_pair(4, COLOR_WHITE, COLOR_BLACK);
    init_pair(5, COLOR_MAGENTA, COLOR_BLACK);
    init_pair(6, COLOR_YELLOW, COLOR_BLACK);
    init_pair(7, COLOR_WHITE, COLOR_BLUE);
    
    init_game();
    
    // POSIX-совместимый главный цикл
    while (running) {
        int ch = getch();
        
        if (ch != ERR) {
            switch(ch) {
                case KEY_LEFT:  if (player_x > 1) player_x--; break;
                case KEY_RIGHT: if (player_x < WIDTH - 2) player_x++; break;
                case KEY_UP:    if (player_y > 0) player_y--; break;
                case KEY_DOWN:  if (player_y < HEIGHT - 3) player_y++; break;
                case '\t': selected_tool = (selected_tool + 1) % 4; break;
                case ' ': player_action(); break;
                case 'm': case 'M': show_shop(); break;
                case 't': case 'T': game_time = 99; break;
                case '1': case '2': case '3': selected_item = ch - '1'; break;
                case 'q': case 'Q': running = 0; break;
            }
        }
        
        update_world();
        draw_interface();
        microsleep(50000); // POSIX задержка
    }
    
    // POSIX-совместимое завершение
    endwin();
    printf("Игра завершена! POSIX-совместимая версия.\n");
    printf("Финальный счет: %d денег за %d дней\n", inventory.money, inventory.day);
    
    return 0;
}
