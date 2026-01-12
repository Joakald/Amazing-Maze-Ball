// Simple Maze Game
// - Title screen ("MAZE BALL", "PRESS SPACE TO START")
// - Level intro screens ("LEVEL X")
// - Gameplay with timer, lives, explosion + reassemble
// - Multiple levels (different maps for LEVEL 1, 2, 3)
// - Game Over screen then back to title
//
// Controls:
//   Up/Down  -> aim
//   Space    -> shoot (in gameplay) / start (in title)

#include <windows.h>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstring>

// ------------------------------------------------------------
// Configuration
// ------------------------------------------------------------

static const int GRID_W = 32;
static const int GRID_H = 24;
static const int CELL_SIZE = 20;                // pixels per cell
static const int SCREEN_W = GRID_W * CELL_SIZE;
static const int SCREEN_H = GRID_H * CELL_SIZE;

// Physics / control
static const float SHOT_SPEED = 300.0f;     // pixels per second
static const float AIM_SPEED = 1.5f;       // radians per second
static const float TIME_LIMIT = 10.0f;      // seconds per shot

static const int START_LIVES = 99;   // change this to whatever you like
static const int START_LEVEL = 1;   // initial level number

// Explosion / reassemble animation
static const int   NUM_PARTICLES = 40;
static const float EXPLOSION_DURATION = 0.35f;
static const float REASSEMBLE_DURATION = 0.35f;
static const float PARTICLE_MAX_RADIUS = 18.0f;

// ------------------------------------------------------------
// Basic color helper (BGR for Win32 32bpp)
// ------------------------------------------------------------

inline uint32_t ColorRGB(uint8_t r, uint8_t g, uint8_t b)
{
    // Win32 32bpp DIBs are little-endian BGRA, so:
    return (uint32_t(b)) |
        (uint32_t(g) << 8) |
        (uint32_t(r) << 16);
}

// Colors
static const uint32_t COLOR_BG = ColorRGB(0, 0, 0);  // border / background
static const uint32_t COLOR_EMPTY = ColorRGB(30, 30, 60);
static const uint32_t COLOR_WALL = ColorRGB(180, 180, 180);
static const uint32_t COLOR_START = ColorRGB(0, 255, 80);
static const uint32_t COLOR_GOAL = ColorRGB(255, 220, 0);
static const uint32_t COLOR_BALL = ColorRGB(255, 80, 80);
static const uint32_t COLOR_AIM = ColorRGB(0, 255, 255);
static const uint32_t COLOR_UI = ColorRGB(255, 255, 255);  // HUD (digits, heart, text)
static const uint32_t COLOR_GOAL_G = ColorRGB(0, 0, 0);  // "G" inside goal
static const uint32_t COLOR_MOVING_WALL = ColorRGB(80, 200, 255); // cyan-ish
static const uint32_t COLOR_KILLER = ColorRGB(255, 0, 0); // magenta-ish

// Forward declaration so we can use FillRectFast in font code
void FillRectFast(int x, int y, int w, int h, uint32_t color);

// Window class name used in RegisterClassEx / CreateWindowEx
const wchar_t CLASS_NAME[] = L"MazeGameWindowClass";


// ------------------------------------------------------------
// Global Win32 / rendering state
// ------------------------------------------------------------

HWND        g_hWnd = nullptr;
BITMAPINFO  g_bmpInfo = {};
uint32_t* g_framebuffer = nullptr;

// ------------------------------------------------------------
// Game modes (screens)
// ------------------------------------------------------------

enum GameMode
{
    MODE_TITLE = 0,
    MODE_LEVEL_INTRO,
    MODE_PLAYING,
    MODE_LEVEL_COMPLETE,  // NEW: level-complete animation
    MODE_GAME_OVER,
    MODE_GAME_FINISHED   // NEW
};

GameMode g_mode = MODE_TITLE;
float    g_modeTimer = 0.0f;   // for LEVEL_INTRO and GAME_OVER timing
float g_levelCompleteElapsed = 0.0f;   // time since level was completed

// ------------------------------------------------------------
// Maze representation
// ------------------------------------------------------------

enum CellType
{
    CELL_EMPTY = 0,
    CELL_WALL = 1,
    CELL_START = 2,
    CELL_GOAL = 3,
    CELL_KILLER = 4,

    // New: diagonal half-walls
    CELL_DIAG_UL,   // upper-left triangle (uses "\" diagonal)
    CELL_DIAG_UR,   // upper-right triangle (uses "/" diagonal)
    CELL_DIAG_LL,   // lower-left triangle (uses "/" diagonal)
    CELL_DIAG_LR    // lower-right triangle (uses "\" diagonal)
};

CellType g_grid[GRID_H][GRID_W];

int g_startCellX = 0;
int g_startCellY = 0;
int g_goalCellX = GRID_W - 1;
int g_goalCellY = 0;

// ------------------------------------------------------------
// Moving wall entities
// ------------------------------------------------------------

struct MovingWall
{
    float x;
    float y;
    float vx;
    float vy;
};

static const int MAX_MOVING_WALLS = 16;
int        g_numMovingWalls = 0;
MovingWall g_movingWalls[MAX_MOVING_WALLS];


// ------------------------------------------------------------
// Level definitions (32 chars per row, 24 rows)
// Outer ring (#) is UI/border; interior is playfield.
// You can add your own LEVEL4, LEVEL5, ... following the same pattern.
// ------------------------------------------------------------

static const char* LEVEL1[GRID_H] =
{
    "################################",
    "#                              #",
    "#    21       21         21    #",
    "#    43       43         43    #",
    "#                              #",
    "################################",
    "####KKK##KKK####KKK#KKKKKK######",
    "#3                            4#",
    "#                              #",
    "#                              #",
    "#                              #",
    "#                              #",
    "#            ##                #",
    "#            ##                #",
    "#            ##                #",
    "#  S         ##            G#  #",
    "#            ##           ###  #",
    "#1           ##KKKKK#          2#",
    "################################",
    "#                              #",
    "#    21       21         21    #",
    "#    43       43         43    #",
    "#                              #",
    "################################"
};

static const char* LEVEL2[GRID_H] =
{
    "################################",
    "#                              #",
    "#    21       21         21    #",
    "#    43       43         43    #",
    "#                              #",
    "################################",
    "#          4###3      4####    #",
    "# S          KG        4###    #",
    "#            KG         4##    #",
    "#            KG          43    #",
    "#            KG                #",
    "#      4###########3         ###",
    "#          V                   #",
    "#                              #",
    "#                              #",
    "#                              #",
    "##1                     2      #",
    "###KKKKKKKK##############KKKKKK#",
    "################################",
    "#                              #",
    "#    21       21         21    #",
    "#    43       43         43    #",
    "#                              #",
    "################################"
};

static const char* LEVEL3[GRID_H] =
{
    "################################",
    "#            # # #             #",
    "#              S               #",
    "#                              #",
    "#                              #",
    "#     #               M#       #",
    "#     K                K       #",
    "#     K                K       #",
    "#     #            M   #       #",
    "#     K                K       #",
    "#     K                K       #",
    "#     #         M      #       #",
    "#     K                K       #",
    "#     K                K       #",
    "#     #      M         #       #",
    "#     K                K       #",
    "#     K                K       #",
    "#     #   M            #       #",
    "#     K                K       #",
    "#     K                K       #",
    "#     #M               #       #",
    "#              G               #",
    "#            # # #             #",
    "################################"
};

static const char* LEVEL4[GRID_H] =
{
    "################################",
    "#3                            4#",
    "#  ##                          #",
    "#  #S                         U#",
    "#              #########       #",
    "#              #KKKKKKK#  ###  #",
    "#              #########       #",
    "#                              #",
    "#                              #",
    "#                              #",
    "#                              #",
    "#                   ##         #",
    "#                   #3M       2#",
    "#                   K      GGG##",
    "#   ####            K  ##  GGG##",
    "#   #KK#            K  ##M     #",
    "#   #KK#            K  #3     2#",
    "#   ####            K        2##",
    "#                   K        4##",
    "#                   #1        4#",
    "#                   43         #",
    "#                             U#",
    "#1M                           2#",
    "################################"
};

static const char* LEVEL5[GRID_H] =
{
    "################################",
    "#            #                 #",
    "#  K#K#K#K#  #                 #",
    "#  #K#K#K#K  #                 #",
    "#  K#K#K#K#  #                 #",
    "#            #                 #",
    "##############    S            #",
    "#KKKKKKKKKKKK###########       #",
    "#KKK                           #",
    "#KKK                           #",
    "####1                         2#",
    "#####M                        ##",
    "#####M                        ##",
    "####3                         4#",
    "#KKK                           #",
    "####1                          #",
    "#####                          #",
    "#####      2###1               #",
    "#####     2#####               #",
    "#####    2######KKKKKKKKK#     #",
    "#####    4######GGGGGGGGG#     #",
    "####3                          #",
    "#KKK                           #",
    "################################"
};


static const char* LEVEL6[GRID_H] =
{
    "################################",
    "#KKKKKKKKKKKKKKKKKKKKKKKKKKKKKK#",
    "#K             #        G     K#",
    "#K             #        G   # K#",
    "#K #         2####1     G     K#",
    "#K #         4####3           K#",
    "#K             S              K#",
    "#K   #                        K#",
    "#K      ###                   K#",
    "#K                       ##   K#",
    "#K                       ##   K#",
    "#K  #                    ##   K#",
    "#K  #                    ##   K#",
    "#K  #                         K#",
    "#K  #                         K#",
    "#K                            K#",
    "#K          ###               K#",
    "#K                            K#",
    "#K   #                        K#",
    "#K   #                 ##     K#",
    "#K      ####           ##     K#",
    "#K                            K#",
    "#KKKKKKKKKKKKKKKKKKKKKKKKKKKKKK#",
    "################################"
};

static const char* LEVEL7[GRID_H] =
{
    "################################",
    "##3          4#KKKKKKKKKKKKKKKK#",
    "#   GGG                  #######",
    "#   GGG        2##1      4######",
    "#   GGG       2####1      4#####",
    "#    #        ##34##1      4####",
    "#             43  4##1      4###",
    "#                  4##1      4##",
    "#      # M      #1  4#3       4#",
    "#      # M      ##             #",
    "#                              #",
    "#    U                         #",
    "#                              #",
    "#    #           U             #",
    "#    #                         #",
    "#    #  M        ## M          #",
    "#    #  M        #K            #",
    "#    #  M        #K            #",
    "#    #  M        ##            #",
    "#                              #",
    "#                       S      #",
    "#                UU            #",
    "#1                            2#",
    "################################"
};

static const char* LEVEL8[GRID_H] =
{
    "################################",
    "#3                   4#KKKKKKKK#",
    "#          ####               K#",
    "#           43                K#",
    "#                             K#",
    "#     M    #  #               ##",
    "#          #  #                #",
    "#          #  #               U#",
    "#          #  #                #",
    "#         G#  #G               #",
    "#  #########  #########   #    #",
    "#1          S            2#G   #",
    "#3                       4#G   #",
    "#  #########  #########   #   ##",
    "#         G#  #G              K#",
    "#          #  #               K#",
    "#          #  #               K#",
    "#          #  #               K#",
    "#                             K#",
    "#1          21                K#",
    "##         ####               K#",
    "#                 M           K#",
    "#KKK#1         2#KKKKKKGGGKKKKK#",
    "################################"
};


static const int NUM_LEVELS = 8;

// Helper: get the map pointer for a given level number (1-based).
inline const char* const* GetLevelDefinition(int level)
{
    if (level <= 1) return LEVEL1;
    if (level == 2) return LEVEL2;
    if (level == 3) return LEVEL3;
    if (level == 4) return LEVEL4;
    if (level == 5) return LEVEL5;
    if (level == 6) return LEVEL6;
    if (level == 7) return LEVEL7;
    // level 3 or higher → use LEVEL3 (so levels 3,4,5,... share the last map)
    return LEVEL8;
}

// ------------------------------------------------------------
// Game state: ball, aiming, timer, level, lives
// ------------------------------------------------------------

bool  g_ballActive = false;
bool  g_reachedGoal = false;
float g_ballX = 0.0f;
float g_ballY = 0.0f;
float g_ballVX = 0.0f;
float g_ballVY = 0.0f;
float g_aimAngle = 0.0f;  // radians

float g_timer = 0.0f;  // seconds remaining for current shot

int   g_currentLevel = 2;     // level index (1-based)
int   g_lives = 20;     // start with 9 lives

// ------------------------------------------------------------
// Explosion / reassemble animation state
// ------------------------------------------------------------

enum AnimState
{
    ANIM_NONE = 0,
    ANIM_EXPLODE,
    ANIM_REASSEMBLE
};

AnimState g_animState = ANIM_NONE;
float     g_animTime = 0.0f;
float     g_explosionCX = 0.0f;
float     g_explosionCY = 0.0f;
float     g_particleAngles[NUM_PARTICLES];

// ------------------------------------------------------------
// Simple 5x7 bitmap font for uppercase letters + digits
// ------------------------------------------------------------

uint8_t g_font5x7[128][7];  // [ASCII char][row]

void InitFont5x7()
{
    // Helper to fill rows for a character
    auto set = [](char c, uint8_t r0, uint8_t r1, uint8_t r2,
        uint8_t r3, uint8_t r4, uint8_t r5, uint8_t r6)
        {
            g_font5x7[(int)c][0] = r0;
            g_font5x7[(int)c][1] = r1;
            g_font5x7[(int)c][2] = r2;
            g_font5x7[(int)c][3] = r3;
            g_font5x7[(int)c][4] = r4;
            g_font5x7[(int)c][5] = r5;
            g_font5x7[(int)c][6] = r6;
        };

    // Space
    set(' ', 0, 0, 0, 0, 0, 0, 0);

    // ---------- LETTERS A–Z (uppercase) ----------

    // A
    set('A',
        0b01110,
        0b10001,
        0b10001,
        0b11111,
        0b10001,
        0b10001,
        0b10001);

    // B
    set('B',
        0b11110,
        0b10001,
        0b10001,
        0b11110,
        0b10001,
        0b10001,
        0b11110);

    // C
    set('C',
        0b01110,
        0b10001,
        0b10000,
        0b10000,
        0b10000,
        0b10001,
        0b01110);

    // D
    set('D',
        0b11110,
        0b10001,
        0b10001,
        0b10001,
        0b10001,
        0b10001,
        0b11110);

    // E
    set('E',
        0b11111,
        0b10000,
        0b10000,
        0b11110,
        0b10000,
        0b10000,
        0b11111);

    // F
    set('F',
        0b11111,
        0b10000,
        0b10000,
        0b11110,
        0b10000,
        0b10000,
        0b10000);

    // G
    set('G',
        0b01110,
        0b10001,
        0b10000,
        0b10111,
        0b10001,
        0b10001,
        0b01110);

    // H
    set('H',
        0b10001,
        0b10001,
        0b10001,
        0b11111,
        0b10001,
        0b10001,
        0b10001);

    // I
    set('I',
        0b01110,
        0b00100,
        0b00100,
        0b00100,
        0b00100,
        0b00100,
        0b01110);

    // J
    set('J',
        0b00111,
        0b00010,
        0b00010,
        0b00010,
        0b00010,
        0b10010,
        0b01100);

    // K
    set('K',
        0b10001,
        0b10010,
        0b10100,
        0b11000,
        0b10100,
        0b10010,
        0b10001);

    // L
    set('L',
        0b10000,
        0b10000,
        0b10000,
        0b10000,
        0b10000,
        0b10000,
        0b11111);

    // M
    set('M',
        0b10001,
        0b11011,
        0b10101,
        0b10101,
        0b10001,
        0b10001,
        0b10001);

    // N
    set('N',
        0b10001,
        0b11001,
        0b10101,
        0b10011,
        0b10001,
        0b10001,
        0b10001);

    // O
    set('O',
        0b01110,
        0b10001,
        0b10001,
        0b10001,
        0b10001,
        0b10001,
        0b01110);

    // P
    set('P',
        0b11110,
        0b10001,
        0b10001,
        0b11110,
        0b10000,
        0b10000,
        0b10000);

    // Q
    set('Q',
        0b01110,
        0b10001,
        0b10001,
        0b10001,
        0b10101,
        0b10010,
        0b01101);

    // R
    set('R',
        0b11110,
        0b10001,
        0b10001,
        0b11110,
        0b10100,
        0b10010,
        0b10001);

    // S
    set('S',
        0b01110,
        0b10001,
        0b10000,
        0b01110,
        0b00001,
        0b10001,
        0b01110);

    // T
    set('T',
        0b11111,
        0b00100,
        0b00100,
        0b00100,
        0b00100,
        0b00100,
        0b00100);

    // U
    set('U',
        0b10001,
        0b10001,
        0b10001,
        0b10001,
        0b10001,
        0b10001,
        0b01110);

    // V
    set('V',
        0b10001,
        0b10001,
        0b10001,
        0b10001,
        0b01010,
        0b01010,
        0b00100);

    // W
    set('W',
        0b10001,
        0b10001,
        0b10001,
        0b10101,
        0b10101,
        0b11011,
        0b10001);

    // X
    set('X',
        0b10001,
        0b01010,
        0b01010,
        0b00100,
        0b01010,
        0b01010,
        0b10001);

    // Y
    set('Y',
        0b10001,
        0b01010,
        0b00100,
        0b00100,
        0b00100,
        0b00100,
        0b00100);

    // Z
    set('Z',
        0b11111,
        0b00010,
        0b00100,
        0b01000,
        0b10000,
        0b10000,
        0b11111);

    // ---------- DIGITS 0–9 ----------

    set('0',
        0b01110,
        0b10001,
        0b10011,
        0b10101,
        0b11001,
        0b10001,
        0b01110);

    set('1',
        0b00100,
        0b01100,
        0b00100,
        0b00100,
        0b00100,
        0b00100,
        0b01110);

    set('2',
        0b01110,
        0b10001,
        0b00001,
        0b00010,
        0b00100,
        0b01000,
        0b11111);

    set('3',
        0b11110,
        0b00001,
        0b00001,
        0b01110,
        0b00001,
        0b00001,
        0b11110);

    set('4',
        0b00010,
        0b00110,
        0b01010,
        0b10010,
        0b11111,
        0b00010,
        0b00010);

    set('5',
        0b11111,
        0b10000,
        0b11110,
        0b00001,
        0b00001,
        0b10001,
        0b01110);

    set('6',
        0b00110,
        0b01000,
        0b10000,
        0b11110,
        0b10001,
        0b10001,
        0b01110);

    set('7',
        0b11111,
        0b00001,
        0b00010,
        0b00100,
        0b01000,
        0b01000,
        0b01000);

    set('8',
        0b01110,
        0b10001,
        0b10001,
        0b01110,
        0b10001,
        0b10001,
        0b01110);

    set('9',
        0b01110,
        0b10001,
        0b10001,
        0b01111,
        0b00001,
        0b00010,
        0b01100);

    // ---------- PUNCTUATION ----------

    // Dot '.'
    set('.',
        0b00000,
        0b00000,
        0b00000,
        0b00000,
        0b00000,
        0b00110,
        0b00110);

    // Comma ','
    set(',',
        0b00000,
        0b00000,
        0b00000,
        0b00000,
        0b00000,
        0b00110,
        0b00100);

    // Exclamation '!'
    set('!',
        0b00100,
        0b00100,
        0b00100,
        0b00100,
        0b00100,
        0b00000,
        0b00100);
}


void DrawChar5x7(int x, int y, char c, uint32_t color, int scale = 2)
{
    if (c < 0 || c > 127) return;

    for (int row = 0; row < 7; ++row)
    {
        uint8_t bits = g_font5x7[(int)c][row];
        for (int col = 0; col < 5; ++col)
        {
            // Bit 4 = leftmost, bit 0 = rightmost
            if (bits & (1 << (4 - col)))
            {
                int px = x + col * scale;
                int py = y + row * scale;
                FillRectFast(px, py, scale, scale, color);
            }
        }
    }
}

void DrawText5x7(int x, int y, const char* text, uint32_t color, int scale = 2)
{
    int cx = x;
    for (size_t i = 0; text[i] != '\0'; ++i)
    {
        char c = text[i];
        DrawChar5x7(cx, y, c, color, scale);
        cx += (5 * scale + scale); // char width + 1 column spacing
    }
}

void DrawTextCentered5x7(int centerY, const char* text, uint32_t color, int scale = 2)
{
    int len = static_cast<int>(std::strlen(text));
    int charWidth = 5 * scale + scale;
    int textWidth = len * charWidth;
    int x = (SCREEN_W - textWidth) / 2;
    int y = centerY - (7 * scale) / 2;
    DrawText5x7(x, y, text, color, scale);
}

// ------------------------------------------------------------
// Forward declarations
// ------------------------------------------------------------

void ResetBallToStart();
void LoadLevel(const char* const* level);
void OnShotFailed();
void UpdateAnimation(float dt);
void DrawParticles();
void OnLevelCompleted();
void StartExplosionAt(float cx, float cy);   // <-- add this
void CancelShot();                           // <-- and this (if CancelShot is defined later)

void ResetMovingWalls();
void AddMovingWallFromCell(int cellX, int cellY, char typeChar);
void UpdateMovingWalls(float dt);
void DrawMovingWalls();
void ResolveBallMovingWallCollisions();
bool IsKillerCell(int cellX, int cellY);

bool IsDiagonalCell(int cellX, int cellY);
void HandleDiagonalBounce(int cellX, int cellY);
void DrawDiagonalCell(int cellX, int cellY, CellType cell);
void ReflectVelocityOnDiagonal(int cellX, int cellY, float& vx, float& vy);
void DrawLevelCompleteEffect();

// ------------------------------------------------------------
// Framebuffer helpers
// ------------------------------------------------------------

void ClearFramebuffer(uint32_t color)
{
    if (!g_framebuffer) return;
    uint32_t* p = g_framebuffer;
    int total = SCREEN_W * SCREEN_H;
    for (int i = 0; i < total; ++i)
        p[i] = color;
}

inline void PutPixel(int x, int y, uint32_t color)
{
    if (!g_framebuffer) return;
    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
    g_framebuffer[y * SCREEN_W + x] = color;
}

void FillRectFast(int x, int y, int w, int h, uint32_t color)
{
    if (!g_framebuffer) return;

    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = x + w;
    int y1 = y + h;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;

    for (int yy = y0; yy < y1; ++yy)
    {
        uint32_t* row = g_framebuffer + yy * SCREEN_W;
        for (int xx = x0; xx < x1; ++xx)
        {
            row[xx] = color;
        }
    }
}

// ------------------------------------------------------------
// Level loading & drawing
// ------------------------------------------------------------

void LoadLevel(const char* const* level)
{
    ResetMovingWalls();

    for (int y = 0; y < GRID_H; ++y)
    {
        const char* row = level[y];
        for (int x = 0; x < GRID_W; ++x)
        {
            char c = row[x];
            CellType cell = CELL_EMPTY;

            switch (c)
            {
            case '#':
                cell = CELL_WALL;
                break;
            case 'S':
                cell = CELL_START;
                g_startCellX = x;
                g_startCellY = y;
                break;
            case 'G':
                cell = CELL_GOAL;
                g_goalCellX = x;
                g_goalCellY = y;
                break;
            case 'K':
                cell = CELL_KILLER;
                break;

                // Moving walls (you already have these)
            case 'M':
                cell = CELL_EMPTY;
                AddMovingWallFromCell(x, y, 'M');
                break;
            case 'U':
                cell = CELL_EMPTY;
                AddMovingWallFromCell(x, y, 'U');
                break;
            case 'V':
                cell = CELL_EMPTY;
                AddMovingWallFromCell(x, y, 'V');
                break;

                // NEW: diagonal walls
            case '1': // upper-left half filled, "\" diagonal
                cell = CELL_DIAG_UL;
                break;
            case '2': // upper-right half filled, "/" diagonal
                cell = CELL_DIAG_UR;
                break;
            case '3': // lower-left half filled, "/" diagonal
                cell = CELL_DIAG_LL;
                break;
            case '4': // lower-right half filled, "\" diagonal
                cell = CELL_DIAG_LR;
                break;

            case ' ':
            default:
                cell = CELL_EMPTY;
                break;
            }

            g_grid[y][x] = cell;
        }
    }

    ResetBallToStart();
}

void CancelShot()
{
    // Only allowed if ball is currently moving
    if (g_ballActive && g_animState == ANIM_NONE)
    {
        g_ballActive = false;
        g_reachedGoal = false;

        // Lose a life
        if (g_lives > 0)
            g_lives--;

        // Start explosion at current ball position
        StartExplosionAt(g_ballX, g_ballY);
    }
}

void DrawGoalLetterG(int cellX, int cellY)
{
    int px = cellX * CELL_SIZE;
    int py = cellY * CELL_SIZE;

    int margin = 3;
    int gx = px + margin;
    int gy = py + margin;
    int gw = CELL_SIZE - 2 * margin;
    int gh = CELL_SIZE - 2 * margin;
    int t = 3; // stroke thickness

    // Big "G" from rectangles inside the goal box
    // Outer C-shape
    FillRectFast(gx, gy, gw, t, COLOR_GOAL_G); // top
    FillRectFast(gx, gy + gh - t, gw, t, COLOR_GOAL_G); // bottom
    FillRectFast(gx, gy, t, gh, COLOR_GOAL_G); // left
    // Inner bar + right segment
    FillRectFast(gx + gw / 2, gy + gh / 2 - t / 2, gw / 2, t, COLOR_GOAL_G); // middle bar
    FillRectFast(gx + gw - t, gy + gh / 2, t, gh / 2, COLOR_GOAL_G); // right lower
}

void DrawInnerBorder()
{
    // Visible wall border just inside the outer black area
    int x0 = CELL_SIZE;
    int y0 = CELL_SIZE;
    int x1 = SCREEN_W - CELL_SIZE;
    int y1 = SCREEN_H - CELL_SIZE;
    int t = 2;

    // top
    FillRectFast(x0, y0, x1 - x0, t, COLOR_WALL);
    // bottom
    FillRectFast(x0, y1 - t, x1 - x0, t, COLOR_WALL);
    // left
    FillRectFast(x0, y0, t, y1 - y0, COLOR_WALL);
    // right
    FillRectFast(x1 - t, y0, t, y1 - y0, COLOR_WALL);
}

void DrawMaze()
{
    for (int y = 0; y < GRID_H; ++y)
    {
        for (int x = 0; x < GRID_W; ++x)
        {
            int px = x * CELL_SIZE;
            int py = y * CELL_SIZE;

            // Outer ring is UI/border only, not maze space.
            if (x == 0 || x == GRID_W - 1 || y == 0 || y == GRID_H - 1)
            {
                FillRectFast(px, py, CELL_SIZE, CELL_SIZE, COLOR_BG);
                continue;
            }

            CellType cell = g_grid[y][x];

            if (cell == CELL_DIAG_UL || cell == CELL_DIAG_UR ||
                cell == CELL_DIAG_LL || cell == CELL_DIAG_LR)
            {
                // Special drawing for diagonal half-walls
                DrawDiagonalCell(x, y, cell);
            }
            else
            {
                uint32_t color = COLOR_EMPTY;

                if (cell == CELL_WALL)   color = COLOR_WALL;
                if (cell == CELL_START)  color = COLOR_START;
                if (cell == CELL_GOAL)   color = COLOR_GOAL;
                if (cell == CELL_KILLER) color = COLOR_KILLER;

                FillRectFast(px, py, CELL_SIZE, CELL_SIZE, color);

                if (cell == CELL_GOAL)
                {
                    DrawGoalLetterG(x, y);
                }
            }

        }
    }

    // Draw the visible border around the labyrinth inside the black frame
    DrawInnerBorder();
}

void DrawDiagonalCell(int cellX, int cellY, CellType cell)
{
    int px = cellX * CELL_SIZE;
    int py = cellY * CELL_SIZE;

    // Base background for empty part
    FillRectFast(px, py, CELL_SIZE, CELL_SIZE, COLOR_EMPTY);

    // Draw triangular wall in COLOR_WALL
    for (int dy = 0; dy < CELL_SIZE; ++dy)
    {
        int x0 = 0;
        int w = 0;

        switch (cell)
        {
        case CELL_DIAG_UL:
            // "\" diagonal, upper-left filled
            // line x = y, fill x in [0, y]
            x0 = px;
            w = dy + 1;
            break;

        case CELL_DIAG_LR:
            // "\" diagonal, lower-right filled
            // line x = y, fill x in [y, CELL_SIZE-1]
            x0 = px + dy;
            w = CELL_SIZE - dy;
            break;

        case CELL_DIAG_UR:
            // "/" diagonal, upper-right filled
            // line x = (CELL_SIZE-1 - y), fill x in [line, end]
            x0 = px + (CELL_SIZE - 1 - dy);
            w = dy + 1;
            break;

        case CELL_DIAG_LL:
            // "/" diagonal, lower-left filled
            // line x = (CELL_SIZE-1 - y), fill x in [0, line]
            x0 = px;
            w = CELL_SIZE - dy;
            break;

        default:
            return;
        }

        if (w > 0)
        {
            FillRectFast(x0, py + dy, w, 1, COLOR_WALL);
        }
    }
}

// ------------------------------------------------------------
// Ball helpers
// ------------------------------------------------------------

void ResetBallToStart()
{
    g_ballActive = false;
    g_reachedGoal = false;
    g_timer = 0.0f;

    g_ballX = (g_startCellX + 0.5f) * CELL_SIZE;
    g_ballY = (g_startCellY + 0.5f) * CELL_SIZE;

    g_ballVX = 0.0f;
    g_ballVY = 0.0f;

    g_animState = ANIM_NONE;
    g_animTime = 0.0f;
}

void FireBall()
{
    if (g_ballActive || g_animState != ANIM_NONE) return;

    g_ballActive = true;
    g_reachedGoal = false;
    g_timer = TIME_LIMIT;

    // Start at the start cell center
    g_ballX = (g_startCellX + 0.5f) * CELL_SIZE;
    g_ballY = (g_startCellY + 0.5f) * CELL_SIZE;

    g_ballVX = std::cos(g_aimAngle) * SHOT_SPEED;
    g_ballVY = std::sin(g_aimAngle) * SHOT_SPEED;
}

void DrawBall()
{
    if (g_animState != ANIM_NONE)
        return; // hidden during explosion/reassemble

    const int r = 5;
    int ix = static_cast<int>(g_ballX + 0.5f);
    int iy = static_cast<int>(g_ballY + 0.5f);
    FillRectFast(ix - r, iy - r, 2 * r, 2 * r, COLOR_BALL);
}

void DrawLifeBall(int x, int y)
{
    // Draw a small ball symbol for the HUD
    const int r = 5;  // radius or half-size (same as gameplay ball)
    for (int dy = -r; dy <= r; ++dy)
    {
        for (int dx = -r; dx <= r; ++dx)
        {
            if (dx * dx + dy * dy <= r * r)
            {
                PutPixel(x + dx, y + dy, COLOR_BALL);
            }
        }
    }
}

void DrawAimArrow()
{
    if (g_animState != ANIM_NONE)
        return;

    if (g_ballActive) return;

    int cx = static_cast<int>(g_ballX + 0.5f);
    int cy = static_cast<int>(g_ballY + 0.5f);

    float len = 40.0f; // pixels

    for (int i = 0; i < static_cast<int>(len); ++i)
    {
        int px = static_cast<int>(cx + std::cos(g_aimAngle) * i);
        int py = static_cast<int>(cy + std::sin(g_aimAngle) * i);
        PutPixel(px, py, COLOR_AIM);
    }
}

// ------------------------------------------------------------
// Explosion & reassemble animation
// ------------------------------------------------------------

void StartExplosionAt(float cx, float cy)
{
    g_animState = ANIM_EXPLODE;
    g_animTime = 0.0f;
    g_explosionCX = cx;
    g_explosionCY = cy;

    const float TWO_PI = 6.28318530718f;
    for (int i = 0; i < NUM_PARTICLES; ++i)
    {
        g_particleAngles[i] = (TWO_PI * i) / NUM_PARTICLES;
    }
}

void UpdateAnimation(float dt)
{
    if (g_animState == ANIM_NONE)
        return;

    g_animTime += dt;

    if (g_animState == ANIM_EXPLODE)
    {
        if (g_animTime >= EXPLOSION_DURATION)
        {
            g_animState = ANIM_REASSEMBLE;
            g_animTime = 0.0f;
        }
    }
    else if (g_animState == ANIM_REASSEMBLE)
    {
        if (g_animTime >= REASSEMBLE_DURATION)
        {
            g_animState = ANIM_NONE;
            g_animTime = 0.0f;

            // After reassemble finishes:
            if (g_lives <= 0)
            {
                // No lives: go to GAME OVER
                g_mode = MODE_GAME_OVER;
                g_modeTimer = 3.0f;
            }
            else
            {
                // Still lives left: ball reappears at start for another try
                ResetBallToStart();
            }
        }
    }
}

void DrawParticles()
{
    if (g_animState == ANIM_NONE)
        return;

    float tNorm = 0.0f;

    if (g_animState == ANIM_EXPLODE)
    {
        tNorm = g_animTime / EXPLOSION_DURATION;
        if (tNorm > 1.0f) tNorm = 1.0f;

        float cx = g_explosionCX;
        float cy = g_explosionCY;

        for (int i = 0; i < NUM_PARTICLES; ++i)
        {
            float ang = g_particleAngles[i];
            float r = tNorm * PARTICLE_MAX_RADIUS;
            int px = static_cast<int>(cx + std::cos(ang) * r);
            int py = static_cast<int>(cy + std::sin(ang) * r);

            FillRectFast(px - 1, py - 1, 3, 3, COLOR_BALL);
        }
    }
    else if (g_animState == ANIM_REASSEMBLE)
    {
        tNorm = g_animTime / REASSEMBLE_DURATION;
        if (tNorm > 1.0f) tNorm = 1.0f;

        float cx = (g_startCellX + 0.5f) * CELL_SIZE;
        float cy = (g_startCellY + 0.5f) * CELL_SIZE;

        for (int i = 0; i < NUM_PARTICLES; ++i)
        {
            float ang = g_particleAngles[i];
            float r = (1.0f - tNorm) * PARTICLE_MAX_RADIUS;
            int px = static_cast<int>(cx + std::cos(ang) * r);
            int py = static_cast<int>(cy + std::sin(ang) * r);

            FillRectFast(px - 1, py - 1, 3, 3, COLOR_BALL);
        }
    }
}

// ------------------------------------------------------------
// HUD: digits (7-seg) + heart + timer + level + lives
// ------------------------------------------------------------

// 7-segment style digits, used for HUD level/lives/timer
void DrawDigit7Seg(int x, int y, int digit, uint32_t color)
{
    if (digit < 0 || digit > 9) return;

    // Segment order: 0=top, 1=upper-left, 2=upper-right,
    //                3=middle, 4=lower-left, 5=lower-right, 6=bottom
    static const bool segTable[10][7] =
    {
        // 0
        { true,  true,  true,  false, true,  true,  true  },
        // 1
        { false, false, true,  false, false, true,  false },
        // 2
        { true,  false, true,  true,  true,  false, true  },
        // 3
        { true,  false, true,  true,  false, true,  true  },
        // 4
        { false, true,  true,  true,  false, true,  false },
        // 5
        { true,  true,  false, true,  false, true,  true  },
        // 6
        { true,  true,  false, true,  true,  true,  true  },
        // 7
        { true,  false, true,  false, false, true,  false },
        // 8
        { true,  true,  true,  true,  true,  true,  true  },
        // 9
        { true,  true,  true,  true,  false, true,  true  }
    };

    const bool* seg = segTable[digit];

    const int w = 12;
    const int h = 20;
    const int th = 3;      // segment thickness

    // Horizontal segments
    if (seg[0])
        FillRectFast(x + 2, y, w - 4, th, color);          // top
    if (seg[3])
        FillRectFast(x + 2, y + h / 2 - th / 2, w - 4, th, color);          // middle
    if (seg[6])
        FillRectFast(x + 2, y + h - th, w - 4, th, color);          // bottom

    // Vertical segments
    if (seg[1])
        FillRectFast(x, y + 2, th, h / 2 - 3, color);       // upper-left
    if (seg[2])
        FillRectFast(x + w - th, y + 2, th, h / 2 - 3, color);       // upper-right
    if (seg[4])
        FillRectFast(x, y + h / 2 + 1, th, h / 2 - 3, color);       // lower-left
    if (seg[5])
        FillRectFast(x + w - th, y + h / 2 + 1, th, h / 2 - 3, color);       // lower-right
}

void DrawDot7Seg(int x, int y, uint32_t color)
{
    FillRectFast(x, y + 14, 4, 4, color);
}

void DrawTwoDigits7Seg(int x, int y, int value, uint32_t color)
{
    if (value < 0) value = 0;
    if (value > 99) value = 99;

    int tens = value / 10;
    int ones = value % 10;

    DrawDigit7Seg(x, y, tens, color);
    DrawDigit7Seg(x + 14, y, ones, color);
}

// simple heart icon for lives
void DrawHeart(int x, int y, uint32_t color)
{
    for (int yy = 0; yy < 16; ++yy)
    {
        for (int xx = 0; xx < 18; ++xx)
        {
            float fx = (xx - 9) / 9.0f;
            float fy = (yy - 8) / 8.0f;

            float a = fx * fx + fy * fy - 0.3f;
            if (a * a * a < fx * fx * fy * fy * fy)
            {
                PutPixel(x + xx, y + yy, color);
            }
        }
    }
}

void DrawLevelCompleteEffect()
{
    // Simple rotating stars around the ball
    const int   NUM_STARS = 8;
    const float PI = 3.14159265f;
    float       t = g_levelCompleteElapsed;

    float cx = g_ballX;
    float cy = g_ballY;

    for (int i = 0; i < NUM_STARS; ++i)
    {
        float baseAngle = (2.0f * PI * i) / NUM_STARS;
        float angle = baseAngle + t * 4.0f;                // spin
        float radius = 12.0f + 4.0f * std::sin(t * 3.0f + i);

        int px = static_cast<int>(cx + std::cos(angle) * radius);
        int py = static_cast<int>(cy + std::sin(angle) * radius);

        // small 3x3 "star" squares
        FillRectFast(px - 1, py - 1, 3, 3, COLOR_GOAL);
    }
}

void DrawTimerAt(int x, int y)
{
    float displayTime = g_timer;
    if (displayTime < 0.0f) displayTime = 0.0f;

    int tenths = static_cast<int>(displayTime * 10.0f + 0.5f);
    if (tenths < 0) tenths = 0;
    if (tenths > 999) tenths = 999;

    int seconds = tenths / 10;
    int dec = tenths % 10;

    int secTens = (seconds / 10) % 10;
    int secOnes = seconds % 10;

    DrawDigit7Seg(x, y, secTens, COLOR_UI); x += 14;
    DrawDigit7Seg(x, y, secOnes, COLOR_UI); x += 14;
    DrawDot7Seg(x, y, COLOR_UI);           x += 8;
    DrawDigit7Seg(x, y, dec, COLOR_UI);
}

void DrawHUD()
{
    int y = 2;
    int x = CELL_SIZE + 4;   // start just inside left border

    // LEVEL (2 digits)
    DrawTwoDigits7Seg(x, y, g_currentLevel, COLOR_UI);
    x += 32;

    // gap
    x += 10;

    // Draw life ball symbol next to the number
    DrawLifeBall(x+10, y+10);

    x += 22;
    DrawTwoDigits7Seg(x, y, g_lives, COLOR_UI);
    x += 32;

    // gap
    x += 10;

    // TIMER
    DrawTimerAt(x, y);
}

// ------------------------------------------------------------
// Game update (physics & input)
// ------------------------------------------------------------

bool IsWallCell(int cellX, int cellY)
{
    // The outer ring is considered a solid wall for physics.
    if (cellX <= 0 || cellX >= GRID_W - 1 ||
        cellY <= 0 || cellY >= GRID_H - 1)
        return true;

    return g_grid[cellY][cellX] == CELL_WALL;
}

bool IsGoalCell(int cellX, int cellY)
{
    if (cellX < 0 || cellX >= GRID_W || cellY < 0 || cellY >= GRID_H)
        return false;
    return g_grid[cellY][cellX] == CELL_GOAL;
}

void ResetMovingWalls()
{
    g_numMovingWalls = 0;
}

void AddMovingWallFromCell(int cellX, int cellY, char typeChar)
{
    if (g_numMovingWalls >= MAX_MOVING_WALLS) return;

    MovingWall& w = g_movingWalls[g_numMovingWalls++];
    w.x = (cellX + 0.5f) * CELL_SIZE;
    w.y = (cellY + 0.5f) * CELL_SIZE;

    // Choose initial velocity based on typeChar
    switch (typeChar)
    {
    case 'M':  // moves horizontally to the right
        w.vx = 160.0f;
        w.vy = 0.0f;
        break;

    case 'U':  // moves straight up
        w.vx = 0.0f;
        w.vy = -160.0f;
        break;

    case 'V':  // diagonal, down-right
        w.vx = 160.0f;
        w.vy = 80.0f;
        break;

    default:   // fallback: diagonal, down-right
        w.vx = 160.0f;
        w.vy = 80.0f;
        break;
    }
}


void UpdateMovingWalls(float dt)
{
    for (int i = 0; i < g_numMovingWalls; ++i)
    {
        MovingWall& w = g_movingWalls[i];

        // Cell where the wall started this update
        int oldCellX = static_cast<int>(w.x / CELL_SIZE);
        int oldCellY = static_cast<int>(w.y / CELL_SIZE);

        // ----- Horizontal move -----
        float newX = w.x + w.vx * dt;
        int cellX = static_cast<int>(newX / CELL_SIZE);
        int cellY = static_cast<int>(w.y / CELL_SIZE);

        if (IsWallCell(cellX, cellY))
        {
            w.vx = -w.vx;
        }
        else
        {
            w.x = newX;
        }

        // ----- Vertical move -----
        float newY = w.y + w.vy * dt;
        cellX = static_cast<int>(w.x / CELL_SIZE);
        cellY = static_cast<int>(newY / CELL_SIZE);

        if (IsWallCell(cellX, cellY))
        {
            w.vy = -w.vy;
        }
        else
        {
            w.y = newY;
        }

        // ----- After movement, check diagonal entry -----
        cellX = static_cast<int>(w.x / CELL_SIZE);
        cellY = static_cast<int>(w.y / CELL_SIZE);

        if ((cellX != oldCellX || cellY != oldCellY) &&
            IsDiagonalCell(cellX, cellY))
        {
            ReflectVelocityOnDiagonal(cellX, cellY, w.vx, w.vy);
        }
    }
}


void ResolveBallMovingWallCollisions()
{
    if (!g_ballActive) return;

    const float ballR = 5.0f;
    const float wallR = 7.0f;
    const float minDist = ballR + wallR;
    const float minDist2 = minDist * minDist;

    for (int i = 0; i < g_numMovingWalls; ++i)
    {
        MovingWall& w = g_movingWalls[i];

        float dx = g_ballX - w.x;
        float dy = g_ballY - w.y;
        float d2 = dx * dx + dy * dy;

        if (d2 <= minDist2)
        {
            // Hit by a moving wall → instant death, like a killer tile
            g_ballActive = false;
            g_reachedGoal = false;
            g_timer = 0.0f;

            OnShotFailed();   // handles lives, explosion, game over logic

            break;            // ball is gone, no need to check other walls
        }
    }
}


void DrawMovingWalls()
{
    const int r = 7; // half-size of "moving wall" block

    for (int i = 0; i < g_numMovingWalls; ++i)
    {
        int ix = static_cast<int>(g_movingWalls[i].x + 0.5f);
        int iy = static_cast<int>(g_movingWalls[i].y + 0.5f);

        FillRectFast(ix - r, iy - r, 2 * r, 2 * r, COLOR_MOVING_WALL);
    }
}

bool IsKillerCell(int cellX, int cellY)
{
    if (cellX < 0 || cellX >= GRID_W || cellY < 0 || cellY >= GRID_H)
        return false;
    return g_grid[cellY][cellX] == CELL_KILLER;
}

bool IsDiagonalCell(int cellX, int cellY)
{
    if (cellX < 0 || cellX >= GRID_W || cellY < 0 || cellY >= GRID_H)
        return false;

    CellType c = g_grid[cellY][cellX];
    return (c == CELL_DIAG_UL || c == CELL_DIAG_UR ||
        c == CELL_DIAG_LL || c == CELL_DIAG_LR);
}

void ReflectVelocityOnDiagonal(int cellX, int cellY, float& vx, float& vy)
{
    if (cellX < 0 || cellX >= GRID_W || cellY < 0 || cellY >= GRID_H)
        return;

    CellType c = g_grid[cellY][cellX];

    const float invSqrt2 = 0.70710678f;
    float nx = 0.0f;
    float ny = 0.0f;

    // Two diagonal orientations:
    // "\" (NW-SE) and "/" (NE-SW)

    if (c == CELL_DIAG_UL || c == CELL_DIAG_LR)
    {
        // "\" diagonal: normal roughly (1, -1)
        nx = invSqrt2;
        ny = -invSqrt2;
    }
    else if (c == CELL_DIAG_UR || c == CELL_DIAG_LL)
    {
        // "/" diagonal: normal roughly (1, 1)
        nx = invSqrt2;
        ny = invSqrt2;
    }
    else
    {
        return; // not a diagonal cell
    }

    // Reflect velocity: v' = v - 2 (v·n) n
    float dot = vx * nx + vy * ny;
    vx = vx - 2.0f * dot * nx;
    vy = vy - 2.0f * dot * ny;
}

// Convenience wrapper for the ball
void HandleDiagonalBounce(int cellX, int cellY)
{
    ReflectVelocityOnDiagonal(cellX, cellY, g_ballVX, g_ballVY);
}



void UpdateBall(float dt)
{
    if (!g_ballActive) return;

    // Cell where the ball started this update
    int oldCellX = static_cast<int>(g_ballX / CELL_SIZE);
    int oldCellY = static_cast<int>(g_ballY / CELL_SIZE);

    // ---------- Horizontal move ----------
    float newX = g_ballX + g_ballVX * dt;
    int cellX = static_cast<int>(newX / CELL_SIZE);
    int cellY = static_cast<int>(g_ballY / CELL_SIZE);

    if (IsWallCell(cellX, cellY))
    {
        g_ballVX = -g_ballVX;
    }
    else
    {
        g_ballX = newX;
    }

    // ---------- Vertical move ----------
    float newY = g_ballY + g_ballVY * dt;
    cellX = static_cast<int>(g_ballX / CELL_SIZE);
    cellY = static_cast<int>(newY / CELL_SIZE);

    if (IsWallCell(cellX, cellY))
    {
        g_ballVY = -g_ballVY;
    }
    else
    {
        g_ballY = newY;
    }

    // ---------- After movement: cell position ----------
    cellX = static_cast<int>(g_ballX / CELL_SIZE);
    cellY = static_cast<int>(g_ballY / CELL_SIZE);

    // If we entered a diagonal cell, reflect once on the diagonal
    if ((cellX != oldCellX || cellY != oldCellY) &&
        IsDiagonalCell(cellX, cellY))
    {
        HandleDiagonalBounce(cellX, cellY);
    }

    // ---------- Goal / killer checks ----------
    if (IsGoalCell(cellX, cellY))
    {
        g_ballActive = false;
        g_reachedGoal = true;
        g_timer = 0.0f;

        // Start level-complete animation for ~3 seconds
        g_mode = MODE_LEVEL_COMPLETE;
        g_modeTimer = 3.0f;     // adjust duration if you like
        g_levelCompleteElapsed = 0.0f;

        return;
    }


    if (IsKillerCell(cellX, cellY))
    {
        g_ballActive = false;
        g_reachedGoal = false;
        g_timer = 0.0f;
        OnShotFailed();      // behaves like timer ran out / cancel
        return;
    }

    // ---------- Countdown timer ----------
    g_timer -= dt;
    if (g_timer <= 0.0f)
    {
        g_timer = 0.0f;
        g_ballActive = false;
        g_reachedGoal = false;
        OnShotFailed();      // lose a life and start explosion/reassemble
    }
}


void HandleInputPlaying(float dt)
{
    // Aim with up/down arrows (continuous while keys are held)
    if (GetAsyncKeyState(VK_UP) & 0x8000)
    {
        g_aimAngle -= AIM_SPEED * dt;
    }
    if (GetAsyncKeyState(VK_DOWN) & 0x8000)
    {
        g_aimAngle += AIM_SPEED * dt;
    }

    // Normalize angle
    const float PI = 3.14159265f;
    const float TWO_PI = 2.0f * PI;
    if (g_aimAngle > PI)      g_aimAngle -= TWO_PI;
    if (g_aimAngle < -PI)     g_aimAngle += TWO_PI;

    // Space: fire OR cancel round on key press
    static bool prevSpaceDown = false;
    bool spaceDown = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;

    if (spaceDown && !prevSpaceDown)
    {
        if (!g_ballActive && g_animState == ANIM_NONE)
        {
            FireBall();        // normal shot
        }
        else if (g_ballActive && g_animState == ANIM_NONE)
        {
            CancelShot();      // <-- NEW: cancel active shot
        }
    }

    prevSpaceDown = spaceDown;
}


void HandleInputTitle()
{
    static bool prevSpaceDown = false;
    bool spaceDown = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;

    if (spaceDown && !prevSpaceDown)
    {
        g_currentLevel = START_LEVEL;
        g_lives = START_LIVES;
        LoadLevel(GetLevelDefinition(g_currentLevel));
        g_mode = MODE_LEVEL_INTRO;
        g_modeTimer = 3.0f;
    }

    prevSpaceDown = spaceDown;
}

void OnShotFailed()
{
    if (g_lives > 0)
        g_lives--;

    // Start explosion animation at the last ball position
    StartExplosionAt(g_ballX, g_ballY);
}

void OnLevelCompleted()
{
    // We just finished g_currentLevel.
    // Check if this was the final level.
    if (g_currentLevel >= NUM_LEVELS)
    {
        // Player finished the final level → go to "Game Finished" screen
        g_mode = MODE_GAME_FINISHED;
        g_modeTimer = 0.0f;   // not used here
        return;
    }

    // Otherwise, move on to the next level
    g_currentLevel++;

    g_reachedGoal = false;
    g_ballActive = false;
    g_animState = ANIM_NONE;
    g_levelCompleteElapsed = 0.0f;

    // Load map for this level (levels beyond NUM_LEVELS are never reached now)
    LoadLevel(GetLevelDefinition(g_currentLevel));

    // Show "LEVEL X" intro
    g_mode = MODE_LEVEL_INTRO;
    g_modeTimer = 3.0f;
}




void UpdateGame(float dt)
{
    switch (g_mode)
    {
    case MODE_TITLE:
        HandleInputTitle();
        break;

    case MODE_LEVEL_INTRO:
        g_modeTimer -= dt;
        if (g_modeTimer <= 0.0f)
        {
            // Enter gameplay
            ResetBallToStart();
            g_mode = MODE_PLAYING;
        }
        break;

    case MODE_PLAYING:
        HandleInputPlaying(dt);
        UpdateBall(dt);
        UpdateMovingWalls(dt);
        UpdateAnimation(dt);
        ResolveBallMovingWallCollisions();
        break;

    case MODE_LEVEL_COMPLETE:
        g_levelCompleteElapsed += dt;
        g_modeTimer -= dt;
        
        if (g_modeTimer <= 0.0f)
        {
            OnLevelCompleted();          // increments level and goes to MODE_LEVEL_INTRO
        }
        break;
        

    case MODE_GAME_OVER:
        g_modeTimer -= dt;
        if (g_modeTimer <= 0.0f)
        {
            g_mode = MODE_TITLE;
            g_currentLevel = START_LEVEL;
            g_lives = START_LIVES;
        }
        break;

    case MODE_GAME_FINISHED:
    {
        // Wait for the player to press SPACE
        static bool prevSpace = false;
        bool space = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;

        if (space && !prevSpace)
        {
            // Return to title screen with fresh state
            g_mode = MODE_TITLE;
            g_currentLevel = START_LEVEL;
            g_lives = START_LIVES;
            g_reachedGoal = false;
            g_ballActive = false;
        }

        prevSpace = space;
    }
    break;

    }


}

// ------------------------------------------------------------
// Rendering a frame
// ------------------------------------------------------------

void RenderFrame()
{
    ClearFramebuffer(COLOR_BG);

    switch (g_mode)
    {
    case MODE_TITLE:
        DrawInnerBorder();
        DrawTextCentered5x7(SCREEN_H / 2 - 100, "AMAZING MAZE BALL", COLOR_UI, 4);
        DrawTextCentered5x7(SCREEN_H / 2 - 40, "USE ARROW UP AND ARROW DOWN TO AIM", COLOR_UI, 2);
        DrawTextCentered5x7(SCREEN_H / 2 - 20, "USE SPACE TO SHOOT OR CANCEL A SHOT", COLOR_UI, 2);
        DrawTextCentered5x7(SCREEN_H / 2 + 0, "REACH THE GOAL WITHIN THE TIME LIMIT", COLOR_UI, 2);
        DrawTextCentered5x7(SCREEN_H / 2 + 20, "BOUNCE THE BALL AGAINST THE WHITE WALLS", COLOR_UI, 2);
        DrawTextCentered5x7(SCREEN_H / 2 + 40, "AVOID THE RED LAVA AND THE MOVING OBJECTS", COLOR_UI, 2);
        DrawTextCentered5x7(SCREEN_H / 2 + 100, "PRESS SPACE TO START", COLOR_UI, 3);
        break;

    case MODE_LEVEL_INTRO:
    {
        DrawInnerBorder();
        char buf[32];
        std::snprintf(buf, sizeof(buf), "LEVEL %d", g_currentLevel);
        DrawTextCentered5x7(SCREEN_H / 2, buf, COLOR_UI, 3);
        break;
    }

    case MODE_PLAYING:
        DrawMaze();
        DrawMovingWalls();
        DrawBall();
        DrawAimArrow();
        DrawParticles();
        DrawHUD();
        break;

    case MODE_LEVEL_COMPLETE:
        DrawMaze();
        DrawMovingWalls();
        DrawBall();
        DrawLevelCompleteEffect();
        DrawHUD();
        break;

    case MODE_GAME_OVER:
        DrawInnerBorder();
        DrawTextCentered5x7(SCREEN_H / 2, "GAME OVER", COLOR_UI, 3);
        break;

    case MODE_GAME_FINISHED:
        DrawInnerBorder();
        DrawTextCentered5x7(SCREEN_H / 2 - 10, "YOU HAVE FINISHED THE GAME", COLOR_UI, 3);
        DrawTextCentered5x7(SCREEN_H / 2 + 20, "PRESS SPACE TO RETURN TO TITLE", COLOR_UI, 2);
        break;
    }
}



// ------------------------------------------------------------
// Win32 boilerplate
// ------------------------------------------------------------

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        if (g_framebuffer)
        {
            StretchDIBits(
                hdc,
                0, 0, SCREEN_W, SCREEN_H,   // destination
                0, 0, SCREEN_W, SCREEN_H,   // source
                g_framebuffer,
                &g_bmpInfo,
                DIB_RGB_COLORS,
                SRCCOPY
            );
        }

        EndPaint(hwnd, &ps);
        return 0;
    }

    default:
        break;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}




bool InitWindow(HINSTANCE hInstance, int nCmdShow)
{
    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.cbClsExtra = 0;
    wc.cbWndExtra = 0;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);  // let Windows clear bg
    wc.lpszMenuName = nullptr;
    wc.lpszClassName = CLASS_NAME;
    wc.hIconSm = wc.hIcon;

    if (!RegisterClassEx(&wc))
        return false;

    // We want a client area of SCREEN_W x SCREEN_H
    RECT wr = { 0, 0, SCREEN_W, SCREEN_H };
    AdjustWindowRectEx(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0);
    int winW = wr.right - wr.left;
    int winH = wr.bottom - wr.top;

    g_hWnd = CreateWindowEx(
        0,
        CLASS_NAME,
        L"Maze Game",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        winW,
        winH,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    if (!g_hWnd)
        return false;

    ShowWindow(g_hWnd, nCmdShow);
    UpdateWindow(g_hWnd);
    return true;
}


bool InitGraphics()
{
    // Allocate framebuffer
    g_framebuffer = new uint32_t[SCREEN_W * SCREEN_H];
    if (!g_framebuffer)
        return false;

    ZeroMemory(&g_bmpInfo, sizeof(g_bmpInfo));
    g_bmpInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    g_bmpInfo.bmiHeader.biWidth = SCREEN_W;
    g_bmpInfo.bmiHeader.biHeight = -SCREEN_H; // negative = top-down DIB
    g_bmpInfo.bmiHeader.biPlanes = 1;
    g_bmpInfo.bmiHeader.biBitCount = 32;
    g_bmpInfo.bmiHeader.biCompression = BI_RGB;
    g_bmpInfo.bmiHeader.biSizeImage = 0;

    return true;
}

// ------------------------------------------------------------
// Entry point (standard main) with real-time dt
// ------------------------------------------------------------

int main()
{
    HINSTANCE hInstance = GetModuleHandle(nullptr);
    int nCmdShow = SW_SHOWDEFAULT;

    if (!InitWindow(hInstance, nCmdShow))
        return -1;

    if (!InitGraphics())
        return -1;

    InitFont5x7();

    g_mode = MODE_TITLE;
    g_currentLevel = START_LEVEL;
    g_lives = START_LIVES;

    MSG msg = {};
    bool running = true;

    LARGE_INTEGER freq;
    LARGE_INTEGER prevCounter;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prevCounter);

    while (running)
    {
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }

        if (!running)
            break;

        LARGE_INTEGER cur;
        QueryPerformanceCounter(&cur);
        double dtSeconds = double(cur.QuadPart - prevCounter.QuadPart) /
            double(freq.QuadPart);
        prevCounter = cur;

        if (dtSeconds > 0.1) dtSeconds = 0.1;

        UpdateGame(static_cast<float>(dtSeconds));
        RenderFrame();                       // draw into framebuffer

        InvalidateRect(g_hWnd, nullptr, FALSE);
        UpdateWindow(g_hWnd);                // let WM_PAINT blit it

        Sleep(1);
    }

    if (g_framebuffer)
    {
        delete[] g_framebuffer;
        g_framebuffer = nullptr;
    }

    return static_cast<int>(msg.wParam);
}


