/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
UART_HandleTypeDef huart2;
DMA_HandleTypeDef hdma_usart2_rx;
DMA_HandleTypeDef hdma_usart2_tx;

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_DMA_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* C game engine; the three functions below are implemented in rpg_asm.s. */
extern int calculate_damage(int attack, int defense);
extern int update_health(int health, int damage);
extern int check_puzzle(int guess, int answer);

#define RX_QUEUE_SIZE 32U  /* Must be power of two. */
static uint8_t rx_byte;
static volatile uint8_t rx_queue[RX_QUEUE_SIZE];
static volatile uint8_t rx_head = 0;
static volatile uint8_t rx_tail = 0;

typedef enum {
    MENU, CHARACTER, DIFFICULTY, EXPLORATION, DIALOGUE,
    INVENTORY, PUZZLE, COMBAT, GAME_OVER, VICTORY, QUIT
} GameState;
typedef enum {
    VILLAGE, FOREST, CAVE, CASTLE_GATE, CASTLE_HALL, TREASURE_ROOM
} Room;
typedef enum { WOLF, GOBLIN, GUARDIAN } Enemy;

static GameState state = MENU;
static GameState resume_state = EXPLORATION;
static Room room = VILLAGE;
static Enemy enemy = WOLF;
static int active_game = 0;
static int character = 1;          /* 1 Warrior, 2 Mage */
static int hard_mode = 0;          /* 0 Easy, 1 Hard */
static int health = 100;
static int potions = 0;
static int has_sword = 0;
static int has_magic_sword = 0;
static int has_key = 0;
static int forest_potion_taken = 0;
static int wolf_defeated = 0;
static int goblin_defeated = 0;
static int riddle_solved = 0;
static int chest_open = 0;
static int gate_open = 0;
static int ghost_spoken = 0;
static int puzzle_number = 0;
static int dialogue_number = 0;
static int enemy_health = 0;

/* The provided syscalls.c does not configure printf output for USART2.
 * Send directly through HAL instead of relying on printf redirection.
 */
static void say(const char *text)
{
    HAL_UART_Transmit(&huart2, (uint8_t *)text, (uint16_t)strlen(text), HAL_MAX_DELAY);
}

static void say_stats(void)
{
    char line[105];
    snprintf(line, sizeof(line), "\r\nHero: %s | Mode: %s | HP: %d | Potions: %d\r\n",
             character == 1 ? "Warrior" : "Mage",
             hard_mode ? "Hard" : "Easy", health, potions);
    say(line);
}

static const char *enemy_name(void)
{
    if (enemy == WOLF) return "Forest Wolf";
    if (enemy == GOBLIN) return "Cave Goblin";
    return "Dark Guardian";
}

static void show_item_art(int item)
{
    if (item == 1) {
        say("\r\n     /\\\r\n    /  \\\r\n    |  |\r\n    |  |\r\n  ==|  |==\r\n     |__|\r\n    [____]\r\n  IRON SWORD\r\n");
    } else if (item == 2) {
        say("\r\n     __\r\n    |  |\r\n   /    \\\r\n  |  ++  |\r\n  |      |\r\n   \\____/\r\n HEALING POTION\r\n");
    } else if (item == 3) {
        say("\r\n    ___\r\n   /   \\\r\n  | ( ) |====+==\r\n   \\___/     |\r\n        SILVER KEY\r\n");
    } else {
        say("\r\n     /\\\r\n    /##\\\r\n    |##|\r\n   ==||==\r\n     ||\r\n  MAGIC SWORD\r\n");
    }
}

static void show_map(void)
{
    say("\r\n---------- AREA MAP ----------\r\n");
    if (room == VILLAGE) {
        say("+------------------------+\r\n| VILLAGE                |\r\n| [P] Elder       S      |\r\n|                     >  |\r\n+------------------------+\r\n");
        say("P = you; S = sword; > = forest exit\r\n");
    } else if (room == FOREST) {
        say("+------------------------+\r\n| FOREST    W     !      |\r\n|   ###    [P]   ###    |\r\n| <             >        |\r\n+------------------------+\r\n");
        say("P = you; W = wolf; ! = potion; > = cave\r\n");
    } else if (room == CAVE) {
        say("+------------------------+\r\n| CAVE  G        [K]     |\r\n|  /--/ [P]  /--/       |\r\n| <                >     |\r\n+------------------------+\r\n");
        say("P = you; G = goblin; K = key in chest\r\n");
    } else if (room == CASTLE_GATE) {
        say("+------------------------+\r\n| CASTLE GATE       #### |\r\n|       [P]         DOOR |\r\n| <                    > |\r\n+------------------------+\r\n");
        say("P = you; DOOR = locked gate\r\n");
    } else if (room == CASTLE_HALL) {
        say("+------------------------+\r\n| HALL     GHOST      M  |\r\n|          [P]           |\r\n| <                    > |\r\n+------------------------+\r\n");
        say("P = you; M = magic sword\r\n");
    } else {
        say("+------------------------+\r\n| TREASURE ROOM    [T]   |\r\n|     BOSS     [P]       |\r\n| <                      |\r\n+------------------------+\r\n");
        say("P = you; T = legendary treasure\r\n");
    }
}

static void render(void)
{
    char line[100];
    switch (state) {
    case MENU:
        say("\r\n================================\r\n"
            " FANTASY ADVENTURE\r\n THE FORGOTTEN KINGDOM\r\n"
            "================================\r\n"
            "1) New Game\r\n2) Continue (same session)\r\n3) Quit\r\n"
            "Press one number; Enter is optional.\r\nChoice: ");
        break;
    case CHARACTER:
        say("\r\n--- CHARACTER SELECTION ---\r\n"
            "1) Warrior (stronger starting defense / HP)\r\n"
            "2) Mage (more attack power)\r\nChoice: ");
        break;
    case DIFFICULTY:
        say("\r\n--- DIFFICULTY ---\r\n"
            "1) Easy (weaker enemies)\r\n"
            "2) Hard (stronger enemies; more damage)\r\nChoice: ");
        break;
    case EXPLORATION:
        say_stats();
        show_map();
        switch (room) {
        case VILLAGE:
            say("A village elder points toward the lost kingdom.\r\n"
                "1) Talk to Elder\r\n2) Pick up Iron Sword\r\n"
                "3) Travel to Forest\r\n4) Inventory\r\n5) Show map again\r\n");
            break;
        case FOREST:
            say("A wolf guards the passage to the cave.\r\n"
                "1) Collect Healing Potion\r\n2) Fight Wolf\r\n"
                "3) Solve Forest Riddle\r\n4) Enter Cave\r\n"
                "5) Return to Village\r\n6) Inventory\r\n7) Map\r\n");
            break;
        case CAVE:
            say("A goblin protects an ancient locked chest.\r\n"
                "1) Fight Goblin\r\n2) Solve Chest Puzzle\r\n"
                "3) Travel to Castle Gate\r\n4) Return to Forest\r\n"
                "5) Inventory\r\n6) Map\r\n");
            break;
        case CASTLE_GATE:
            say("A silver lock and a directional seal block the gate.\r\n"
                "1) Solve Gate Puzzle\r\n2) Enter Castle Hall\r\n"
                "3) Return to Cave\r\n4) Inventory\r\n5) Map\r\n");
            break;
        case CASTLE_HALL:
            say("A ghost waits in the abandoned castle hall.\r\n"
                "1) Talk to Ghost King\r\n2) Collect Magic Sword\r\n"
                "3) Enter Treasure Room\r\n4) Return to Gate\r\n"
                "5) Inventory\r\n6) Map\r\n");
            break;
        case TREASURE_ROOM:
            say("The Dark Guardian stands between you and the treasure.\r\n"
                "1) Fight Dark Guardian\r\n2) Return to Hall\r\n"
                "3) Inventory\r\n4) Map\r\n");
            break;
        }
        say("M) Main Menu (pauses game)\r\nChoice: ");
        break;
    case DIALOGUE:
        if (dialogue_number == 1) {
            say("\r\nELDER: Find the silver key in the cave.\r\n"
                "Solve the forest riddle and defeat the wolf to reach it.\r\n");
        } else {
            say("\r\nGHOST KING: A guardian watches the treasure.\r\n"
                "The magic sword may help you defeat it.\r\n");
        }
        say("1) Continue exploring\r\nChoice: ");
        break;
    case INVENTORY:
        say_stats();
        say("\r\n---------- INVENTORY ----------\r\n");
        if (has_sword) show_item_art(1);
        if (potions) show_item_art(2);
        if (has_key) show_item_art(3);
        if (has_magic_sword) show_item_art(4);
        if (!has_sword && !potions && !has_key && !has_magic_sword)
            say("(Empty)\r\n");
        say("1) Use Healing Potion\r\n2) Return\r\nChoice: ");
        break;
    case PUZZLE:
        say("\r\n========== PUZZLE ==========\r\n");
        if (puzzle_number == 1)
            say("FOREST RIDDLE: What has pages but is not a tree?\r\n"
                "1) Book  2) Clock  3) Stone\r\n");
        else if (puzzle_number == 2)
            say("CHEST LOCK: What comes next? 2, 4, 6, ?\r\n"
                "1) 7  2) 8  3) 9\r\n");
        else
            say("GATE SEAL: Which direction is opposite NORTH?\r\n"
                "1) West  2) East  3) South\r\n");
        say("B) Back to exploration\r\nChoice: ");
        break;
    case COMBAT:
        snprintf(line, sizeof(line), "\r\n--- COMBAT: %s ---\r\nEnemy HP: %d | Your HP: %d\r\n",
                 enemy_name(), enemy_health, health);
        say(line);
        say("1) Attack\r\n2) Use Potion\r\n3) Flee\r\nChoice: ");
        break;
    case GAME_OVER:
        say("\r\n**************************\r\n"
            "      GAME OVER\r\n"
            "**************************\r\n"
            "1) New game\r\n2) Main menu\r\n3) Quit\r\nChoice: ");
        break;
    case VICTORY:
        say("\r\n================================\r\n"
            "       VICTORY!\r\n"
            "================================\r\n"
            "       ____________\r\n"
            "      /___________/|\r\n"
            "     | * TREASURE | |\r\n"
            "     |____________|/\r\n"
            "You recovered the legendary treasure!\r\n"
            "1) New game\r\n2) Main menu\r\n3) Quit\r\nChoice: ");
        break;
    case QUIT:
        say("\r\nThanks for playing! Press the NUCLEO RESET button to restart.\r\n");
        break;
    }
}

static void new_game(void)
{
    room = VILLAGE;
    health = (character == 1 ? 110 : 90);
    if (hard_mode) health -= 10;
    potions = 0;
    has_sword = has_magic_sword = has_key = 0;
    forest_potion_taken = 0;
    wolf_defeated = goblin_defeated = 0;
    riddle_solved = chest_open = gate_open = ghost_spoken = 0;
    active_game = 1;
    state = EXPLORATION;
    say("\r\nYour adventure begins in the Village!\r\n");
}

static void drink_potion(void)
{
    if (potions == 0) {
        say("\r\nYou do not have a potion.\r\n");
    } else {
        int max_hp = (character == 1 ? 110 : 90) - (hard_mode ? 10 : 0);
        potions--;
        health += hard_mode ? 20 : 30;
        if (health > max_hp) health = max_hp;
        say("\r\nYou used a healing potion.\r\n");
    }
}

static void start_battle(Enemy new_enemy)
{
    enemy = new_enemy;
    if (enemy == WOLF) enemy_health = hard_mode ? 38 : 22;
    else if (enemy == GOBLIN) enemy_health = hard_mode ? 44 : 26;
    else enemy_health = hard_mode ? 65 : 36;
    state = COMBAT;
    say("\r\nAn enemy attacks!\r\n");
}

static void enemy_turn(void)
{
    int damage = (enemy == GUARDIAN ? 12 : enemy == GOBLIN ? 8 : 6);
    if (hard_mode) damage += 6;
    if (character == 1) damage -= 2;  /* Warrior armor */
    health = update_health(health, damage);
    char line[92];
    snprintf(line, sizeof(line), "%s hit you for %d damage.\r\n", enemy_name(), damage);
    say(line);
    if (health <= 0) {
        active_game = 0;
        state = GAME_OVER;
    }
}

static void handle_choice(char c)
{
    char line[100];
    if (c == '\r' || c == '\n' || c == ' ' || c == '\t') return;
    // Add spacing between player choices
    say("\r\n\r\n");
    say("================================================\r\n");
    say("\r\n\r\n");
    /* Allow a menu return during gameplay; return to the same mode with Continue. */
    if ((c == 'm' || c == 'M') && active_game && state != MENU &&
        state != VICTORY && state != GAME_OVER && state != QUIT) {
        resume_state = state;
        state = MENU;
        render();
        return;
    }
    switch (state) {
    case MENU:
        if (c == '1') { active_game = 0; state = CHARACTER; }
        else if (c == '2') {
            if (active_game) state = resume_state;
            else say("\r\nNo paused game. Choose New Game first.\r\n");
        } else if (c == '3') { active_game = 0; state = QUIT; }
        else say("\r\nEnter 1, 2 or 3.\r\n");
        break;
    case CHARACTER:
        if (c == '1' || c == '2') { character = c - '0'; state = DIFFICULTY; }
        else say("\r\nChoose 1 (Warrior) or 2 (Mage).\r\n");
        break;
    case DIFFICULTY:
        if (c == '1' || c == '2') { hard_mode = (c == '2'); new_game(); }
        else say("\r\nChoose 1 (Easy) or 2 (Hard).\r\n");
        break;
    case EXPLORATION:
        switch (room) {
        case VILLAGE:
            if (c == '1') { dialogue_number = 1; state = DIALOGUE; }
            else if (c == '2') {
                if (!has_sword) { has_sword = 1; say("\r\nYou found an Iron Sword!\r\n"); show_item_art(1); }
                else say("\r\nYou already have the Iron Sword.\r\n");
            } else if (c == '3') room = FOREST;
            else if (c == '4') state = INVENTORY;
            else if (c != '5') say("\r\nChoose a listed option.\r\n");
            break;
        case FOREST:
            if (c == '1') {
                if (!forest_potion_taken) {
                    forest_potion_taken = 1; potions++; say("\r\nYou picked up a Healing Potion!\r\n"); show_item_art(2);
                } else say("\r\nYou already collected this potion.\r\n");
            } else if (c == '2') {
                if (!wolf_defeated) start_battle(WOLF);
                else say("\r\nThe wolf has already been defeated.\r\n");
            } else if (c == '3') {
                if (!riddle_solved) { puzzle_number = 1; state = PUZZLE; }
                else say("\r\nForest riddle already solved.\r\n");
            } else if (c == '4') {
                if (wolf_defeated && riddle_solved) room = CAVE;
                else say("\r\nDefeat the wolf AND solve the forest riddle first.\r\n");
            } else if (c == '5') room = VILLAGE;
            else if (c == '6') state = INVENTORY;
            else if (c != '7') say("\r\nChoose a listed option.\r\n");
            break;
        case CAVE:
            if (c == '1') {
                if (!goblin_defeated) start_battle(GOBLIN);
                else say("\r\nGoblin already defeated.\r\n");
            } else if (c == '2') {
                if (!goblin_defeated) say("\r\nDefeat the goblin before opening its chest.\r\n");
                else if (!chest_open) { puzzle_number = 2; state = PUZZLE; }
                else say("\r\nThe chest is already open.\r\n");
            } else if (c == '3') {
                if (has_key) room = CASTLE_GATE;
                else say("\r\nFind the Silver Key first.\r\n");
            } else if (c == '4') room = FOREST;
            else if (c == '5') state = INVENTORY;
            else if (c != '6') say("\r\nChoose a listed option.\r\n");
            break;
        case CASTLE_GATE:
            if (c == '1') {
                if (!has_key) say("\r\nThe silver lock needs the Silver Key.\r\n");
                else if (!gate_open) { puzzle_number = 3; state = PUZZLE; }
                else say("\r\nThe castle gate is already unlocked.\r\n");
            } else if (c == '2') {
                if (gate_open) room = CASTLE_HALL;
                else say("\r\nSolve the gate seal first.\r\n");
            } else if (c == '3') room = CAVE;
            else if (c == '4') state = INVENTORY;
            else if (c != '5') say("\r\nChoose a listed option.\r\n");
            break;
        case CASTLE_HALL:
            if (c == '1') { dialogue_number = 2; ghost_spoken = 1; state = DIALOGUE; }
            else if (c == '2') {
                if (!has_magic_sword) {
                    has_magic_sword = 1;
                    say("\r\nYou acquired the Magic Sword (+5 damage)!\r\n");
                    show_item_art(4);
                } else say("\r\nYou already have the Magic Sword.\r\n");
            } else if (c == '3') room = TREASURE_ROOM;
            else if (c == '4') room = CASTLE_GATE;
            else if (c == '5') state = INVENTORY;
            else if (c != '6') say("\r\nChoose a listed option.\r\n");
            break;
        case TREASURE_ROOM:
            if (c == '1') start_battle(GUARDIAN);
            else if (c == '2') room = CASTLE_HALL;
            else if (c == '3') state = INVENTORY;
            else if (c != '4') say("\r\nChoose a listed option.\r\n");
            break;
        }
        break;
    case DIALOGUE:
        if (c == '1') state = EXPLORATION;
        else say("\r\nPress 1 to continue.\r\n");
        break;
    case INVENTORY:
        if (c == '1') drink_potion();
        else if (c == '2') state = EXPLORATION;
        else say("\r\nChoose 1 to heal or 2 to return.\r\n");
        break;
    case PUZZLE:
        if (c == 'b' || c == 'B') state = EXPLORATION;
        else if (c >= '1' && c <= '3') {
            int correct = (puzzle_number == 1 ? 1 : puzzle_number == 2 ? 2 : 3);
            if (check_puzzle((int)(c - '0'), correct)) {
                say("\r\nCorrect! The challenge is complete.\r\n");
                if (puzzle_number == 1) riddle_solved = 1;
                else if (puzzle_number == 2) {
                    chest_open = 1; has_key = 1;
                    say("\r\nYou found a Silver Key!\r\n");
                    show_item_art(3);
                } else gate_open = 1;
                state = EXPLORATION;
            } else say("\r\nIncorrect. Try another answer, or press B to leave.\r\n");
        } else say("\r\nChoose 1, 2, 3, or B.\r\n");
        break;
    case COMBAT:
        if (c == '1') {
            int atk = (character == 1 ? 14 : 17) + (has_sword ? 3 : 0)
                      + (has_magic_sword ? 5 : 0);
            int def = hard_mode ? 4 : 2;
            int damage = calculate_damage(atk, def);
            enemy_health = update_health(enemy_health, damage);
            snprintf(line, sizeof(line), "You deal %d damage!\r\n", damage);
            say(line);
            if (enemy_health == 0) {
                say("\r\nEnemy defeated!\r\n");
                if (enemy == WOLF) wolf_defeated = 1;
                else if (enemy == GOBLIN) goblin_defeated = 1;
                else { active_game = 0; state = VICTORY; }
                if (state != VICTORY) state = EXPLORATION;
            } else enemy_turn();
        } else if (c == '2') {
            if (potions > 0) { drink_potion(); enemy_turn(); }
            else say("\r\nNo potions. Choose Attack or Flee.\r\n");
        } else if (c == '3') { state = EXPLORATION; say("\r\nYou escaped the battle.\r\n"); }
        else say("\r\nChoose 1, 2, or 3.\r\n");
        break;
    case GAME_OVER:
    case VICTORY:
        if (c == '1') { active_game = 0; state = CHARACTER; }
        else if (c == '2') { active_game = 0; state = MENU; }
        else if (c == '3') { active_game = 0; state = QUIT; }
        else say("\r\nEnter 1, 2, or 3.\r\n");
        break;
    case QUIT:
        return;
    }
    render();
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  MX_DMA_Init();
  /* USER CODE BEGIN 2 */
  /* Arm one-byte USART2 reception once. The callback re-arms it thereafter. */
  if (HAL_UART_Receive_IT(&huart2, &rx_byte, 1) != HAL_OK) Error_Handler();
  render();
  /* USER CODE END 2 */

  /* Process UART characters received by the interrupt callback. */
  while (1)
  {
      if (rx_tail != rx_head) {
          char c = (char)rx_queue[rx_tail];
          rx_tail = (uint8_t)((rx_tail + 1U) & (RX_QUEUE_SIZE - 1U));
          handle_choice(c);
      }
  }
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK)
  {
    Error_Handler();
  }
  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 1;
  RCC_OscInitStruct.PLL.PLLN = 10;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV7;
  RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
  RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * Enable DMA controller clock
  */
static void MX_DMA_Init(void)
{

  /* DMA controller clock enable */
  __HAL_RCC_DMA1_CLK_ENABLE();

  /* DMA interrupt init */
  /* DMA1_Channel6_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Channel6_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(DMA1_Channel6_IRQn);
  /* DMA1_Channel7_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Channel7_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(DMA1_Channel7_IRQn);

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

}

/* USER CODE BEGIN 4 */
/* IRQ: queue received characters and re-arm reception. No blocking TX here. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        uint8_t next = (uint8_t)((rx_head + 1U) & (RX_QUEUE_SIZE - 1U));
        if (next != rx_tail) {
            rx_queue[rx_head] = rx_byte;
            rx_head = next;
        }
        HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
    }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
