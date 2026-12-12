/*
 * 오리지널 자판기 프로그램 (동전 및 지폐 자판기)
 *
 *  - 진열대: 4행 x 5열, 칸마다 최대 10개  ->  3차원 배열 slot[4][5][10]
 *  - 상품 가격: 실행(초기화)할 때마다 랜덤으로 정함
 *               (100원 단위, 1,000원 ~ 2,200원, 물은 최저 가격 1,000원 고정)
 *  - 사용 가능한 돈: 10000, 5000, 1000, 500, 100, 50
 *  - 흐름: 돈 넣기(insert) -> 상품 선택(select) -> 결과(result)
 *        금액 확인: 초과 -> 결제 -> 대기 (살 수 있는 상품에 불빛, 반환 가능)
 *                   동일 -> 결제
 *                   부족 -> 부족한 금액 출력 -> 대기
 *  - 화폐 인식: 넣은 돈을 일정 확률로 "인식 불가" 처리하고 반환 (가짜 돈 대비)
 *  - 보류함(escrow): 넣은 돈은 결제 전까지 따로 보관했다가,
 *                    바로 반환하면 넣은 돈 그대로 돌려준다
 *  - 거스름돈 재고: adminMachinePay (5000원 5장, 1000원 60장,
 *                   500원 80개, 100원 100개, 50원 40개)
 *                   처음 개수의 10% 이하로 남으면 관리자 알림
 *  - 관리자 모드: 재고 확인, 매출 확인, 거스름돈 재고 확인, 자판기 초기화(reset)
 *  - 입력: 숫자만 받고, 문자가 들어오면 다시 입력받음
 *
 *  이름 규칙: 구조체(클래스) 타입은 파스칼 표기법 (Machine)
 *            함수와 변수는 카멜 표기법 (readInt, buyCount, adminMachinePay)
 *            #define 상수는 대문자 (ROWS, PRICE_MIN)
 */
#define _CRT_SECURE_NO_WARNINGS /* Visual Studio scanf/strtol 경고 방지 */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ROWS 4
#define COLS 5
#define DEPTH 10 /* 한 칸에 들어가는 최대 개수 */
#define PRODUCT_COUNT (ROWS * COLS)

#define PRICE_MIN 1000 /* 최저 가격 = 물 가격 */
#define PRICE_MAX 2200
#define PRICE_UNIT 100

#define ADMIN_PIN 1234

/* 물의 진열 위치 (4행 5열) */
#define WATER_ROW 3
#define WATER_COL 4

/* 거스름돈이 처음 개수의 몇 % 이하로 남으면 관리자에게 알릴지 */
#define LOW_PAY_PERCENT 10

/* 화폐 인식 실패 확률(%). 컴파일할 때 -DRECOGNITION_FAIL_PERCENT=0 처럼 바꿀 수 있다 */
#ifndef RECOGNITION_FAIL_PERCENT
#define RECOGNITION_FAIL_PERCENT 10
#endif

static const int acceptedMoney[] = {10000, 5000, 1000, 500, 100, 50};

/* 거스름돈으로 쓰는 화폐와 처음 넣어 두는 개수 */
static const int changeUnits[] = {5000, 1000, 500, 100, 50};
static const int initialPay[] = {5, 60, 80, 100, 40};

#define ACCEPTED_COUNT ((int)(sizeof acceptedMoney / sizeof acceptedMoney[0]))
#define CHANGE_COUNT ((int)(sizeof changeUnits / sizeof changeUnits[0]))

/* 상품 이름: 전부 소문자, 한글은 영어로 */
static const char *productNames[ROWS][COLS] = {
    {"mirinda orange", "mirinda pineapple", "chocosongi", "goraebap", "kancho"},
    {"digestive", "pocari", "pepsi zero", "coca cola", "otte"},
    {"ace", "mielo fiber", "chilsung cider", "mitz", "choco heim"},
    {"white heim", "saeukkang(small)", "chocopie(2p)", "2%", "water"},
};

typedef struct {
    int price[ROWS][COLS];
    int slot[ROWS][COLS][DEPTH];           /* 1 = 상품 있음, 0 = 빈 자리 */
    int soldCount[ROWS][COLS];             /* 판매된 상품 개수 */
    int totalSales;                        /* 전체 매출 */
    int balance;                           /* 현재 투입 금액 (보류함 + 남은 금액) */
    int escrow[ACCEPTED_COUNT];            /* 보류함: 아직 결제 안 된 넣은 돈 (acceptedMoney 순서) */
    int adminMachinePay[CHANGE_COUNT];     /* 거스름돈 재고 (changeUnits 순서) */
    int cashbox10000;                      /* 만 원권 보관함 (거스름돈으로 안 씀) */
    int lowAlerted[CHANGE_COUNT];          /* 거스름돈 부족 알림을 이미 보냈는지 */
} Machine;

/* ───────────────────────── 입력 / 출력 도우미 ───────────────────────── */

/* 한 줄을 읽어 정수로 바꾼다. 숫자가 아니면 다시 묻는다.
 * 입력이 끝나면(EOF) 0, 성공하면 1을 돌려준다. */
static int readInt(const char *prompt, int *out)
{
    char line[64];

    for (;;) {
        char *end;
        long value;

        printf("%s", prompt);
        fflush(stdout);
        if (fgets(line, sizeof line, stdin) == NULL)
            return 0;

        /* 너무 긴 입력은 줄 끝까지 버린다 */
        if (strchr(line, '\n') == NULL) {
            int ch;
            while ((ch = getchar()) != '\n' && ch != EOF)
                ;
        }

        value = strtol(line, &end, 10);
        int gotNumber = (end != line); /* 숫자를 하나라도 읽었는지 (공백 건너뛰기 전에 확인) */
        while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')
            end++;

        if (gotNumber && *end == '\0' && value >= INT_MIN && value <= INT_MAX) {
            *out = (int)value;
            return 1;
        }
        printf("  숫자만 입력할 수 있습니다. 다시 입력해 주세요.\n");
    }
}

/* 12345 -> "12,345" */
static const char *won(int amount, char *buf, size_t size)
{
    if (amount >= 1000)
        snprintf(buf, size, "%d,%03d", amount / 1000, amount % 1000);
    else
        snprintf(buf, size, "%d", amount);
    return buf;
}

/* 지폐는 "장", 동전은 "개" */
static const char *unitWord(int money)
{
    return money >= 1000 ? "장" : "개";
}

/* ───────────────────────── 자판기 상태 관리 ───────────────────────── */

static void assignPrices(Machine *m)
{
    int steps = (PRICE_MAX - PRICE_MIN) / PRICE_UNIT + 1;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            m->price[r][c] = PRICE_MIN + (rand() % steps) * PRICE_UNIT;
    m->price[WATER_ROW][WATER_COL] = PRICE_MIN; /* 물은 최저 가격 */
}

static void refillStock(Machine *m)
{
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            for (int d = 0; d < DEPTH; d++)
                m->slot[r][c][d] = 1;
}

static void clearSales(Machine *m)
{
    memset(m->soldCount, 0, sizeof m->soldCount);
    m->totalSales = 0;
}

static void refillPay(Machine *m)
{
    for (int i = 0; i < CHANGE_COUNT; i++)
        m->adminMachinePay[i] = initialPay[i];
    m->cashbox10000 = 0;
    memset(m->lowAlerted, 0, sizeof m->lowAlerted);
}

static void initMachine(Machine *m)
{
    assignPrices(m);
    refillStock(m);
    clearSales(m);
    refillPay(m);
    memset(m->escrow, 0, sizeof m->escrow);
    m->balance = 0;
}

/* 배열 점검: 한 칸에 남은 상품 수를 센다 */
static int stockOf(const Machine *m, int r, int c)
{
    int count = 0;
    for (int d = 0; d < DEPTH; d++)
        count += m->slot[r][c][d];
    return count;
}

/* 배열에서 값을 하나씩 뺀다 (맨 앞 상품부터 나감) */
static void takeItems(Machine *m, int r, int c, int buyCount)
{
    for (int d = DEPTH - 1; d >= 0 && buyCount > 0; d--) {
        if (m->slot[r][c][d] == 1) {
            m->slot[r][c][d] = 0;
            buyCount--;
        }
    }
}

/* ───────────────────────── 거스름돈 (adminMachinePay) ───────────────────────── */

/* acceptedMoney 안의 위치 (보류함 칸 번호) */
static int acceptedIndex(int money)
{
    for (int i = 0; i < ACCEPTED_COUNT; i++)
        if (acceptedMoney[i] == money)
            return i;
    return -1;
}

/* 보류함에 들어 있는 돈의 합계 */
static int escrowTotal(const Machine *m)
{
    int total = 0;
    for (int i = 0; i < ACCEPTED_COUNT; i++)
        total += acceptedMoney[i] * m->escrow[i];
    return total;
}

/* amount 원을 거스름돈 재고로 내줄 수 있는지 계산한다.
 * withEscrow 가 1이면 "보류함의 돈이 금고로 들어간 뒤"를 가정한다 (결제 직후 상황).
 * 큰 돈부터 재고가 허락하는 만큼 쓰고, 화폐별 개수를 out에 담는다.
 * (5000/1000/500/100/50 은 각각 아래 단위의 배수라서 이 방법이면
 *  만들 수 있는 금액은 반드시 찾아낸다.)
 * 딱 맞게 만들 수 있으면 1, 아니면 0. */
static int planChange(const Machine *m, int amount, int withEscrow,
                      int out[CHANGE_COUNT])
{
    for (int i = 0; i < CHANGE_COUNT; i++) {
        int have = m->adminMachinePay[i];
        if (withEscrow)
            have += m->escrow[acceptedIndex(changeUnits[i])];

        int n = amount / changeUnits[i];
        if (n > have)
            n = have;
        out[i] = n;
        amount -= n * changeUnits[i];
    }
    return amount == 0;
}

/* 결제: 보류함의 돈을 금고로 옮긴다 (만 원권은 보관함, 나머지는 거스름돈 재고) */
static void moveEscrowToPay(Machine *m)
{
    for (int i = 0; i < ACCEPTED_COUNT; i++) {
        int money = acceptedMoney[i];
        if (money == 10000) {
            m->cashbox10000 += m->escrow[i];
        } else {
            for (int k = 0; k < CHANGE_COUNT; k++)
                if (changeUnits[k] == money)
                    m->adminMachinePay[k] += m->escrow[i];
        }
        m->escrow[i] = 0;
    }
}

/* 거스름돈이 처음 개수의 10% 이하인지 */
static int isLowPay(const Machine *m, int i)
{
    return m->adminMachinePay[i] * 100 <= initialPay[i] * LOW_PAY_PERCENT;
}

/* 10% 이하로 떨어진 화폐가 있으면 관리자에게 알림을 보낸다 (화폐마다 한 번).
 * 손님이 낸 돈이 들어와서 다시 10%를 넘으면 알림 기록을 지운다. */
static void checkLowPay(Machine *m)
{
    char buf[16];

    for (int i = 0; i < CHANGE_COUNT; i++) {
        if (isLowPay(m, i) && !m->lowAlerted[i]) {
            printf("  [관리자 알림] 거스름돈 %s원이 %d%s 남았습니다.\n",
                   won(changeUnits[i], buf, sizeof buf),
                   m->adminMachinePay[i], unitWord(changeUnits[i]));
            m->lowAlerted[i] = 1;
        } else if (!isLowPay(m, i)) {
            m->lowAlerted[i] = 0;
        }
    }
}

/* 반환: 보류함의 돈은 넣은 그대로, 결제 후 남은 금액은 거스름돈 재고에서 돌려준다 */
static void returnMoney(Machine *m)
{
    char buf[16];
    int plan[CHANGE_COUNT];
    int fromEscrow = escrowTotal(m);
    int fromPay = m->balance - fromEscrow; /* 결제하고 남은 금액 */

    if (m->balance == 0)
        return;

    /* 결제할 때 미리 확인하므로 원래는 일어나지 않는다 */
    if (fromPay > 0 && !planChange(m, fromPay, 0, plan)) {
        printf("  거스름돈이 부족합니다. 관리자에게 문의해 주세요.\n");
        return;
    }

    printf("  %s원을 돌려드립니다.\n", won(m->balance, buf, sizeof buf));

    if (fromEscrow > 0) {
        printf("   [넣으신 돈 그대로]\n");
        for (int i = 0; i < ACCEPTED_COUNT; i++) {
            if (m->escrow[i] > 0) {
                printf("    %6s원 x %d%s\n", won(acceptedMoney[i], buf, sizeof buf),
                       m->escrow[i], unitWord(acceptedMoney[i]));
                m->escrow[i] = 0;
            }
        }
    }

    if (fromPay > 0) {
        printf("   [거스름돈]\n");
        for (int i = 0; i < CHANGE_COUNT; i++) {
            if (plan[i] > 0) {
                printf("    %6s원 x %d%s\n", won(changeUnits[i], buf, sizeof buf),
                       plan[i], unitWord(changeUnits[i]));
                m->adminMachinePay[i] -= plan[i];
            }
        }
        checkLowPay(m);
    }
    m->balance = 0;
}

/* ───────────────────────── 화면 ───────────────────────── */

/* 불빛: 남은 금액으로 1개 살 수 있고, 산 뒤 거스름돈도 내줄 수 있는 상품 */
static int isLit(const Machine *m, int r, int c)
{
    int price = m->price[r][c];
    int tmp[CHANGE_COUNT];
    return m->balance >= price && stockOf(m, r, c) > 0 &&
           planChange(m, m->balance - price, 1, tmp);
}

static int litCount(const Machine *m)
{
    int count = 0;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            count += isLit(m, r, c);
    return count;
}

static void showProducts(const Machine *m)
{
    char buf[16];

    printf("\n======================= 자판기 =======================\n");
    printf(" 번호  상품명              가격      재고\n");
    for (int r = 0; r < ROWS; r++) {
        printf("------------------------------------------------------\n");
        for (int c = 0; c < COLS; c++) {
            int no = r * COLS + c + 1;
            int stock = stockOf(m, r, c);

            printf(" [%2d] %-18s %6s원  ", no, productNames[r][c],
                   won(m->price[r][c], buf, sizeof buf));
            if (stock == 0)
                printf("품절");
            else
                printf("%2d개", stock);
            if (isLit(m, r, c))
                printf("   ● 구매 가능");
            printf("\n");
        }
    }
    printf("======================================================\n");
}

/* ───────────────────────── 손님 기능 ───────────────────────── */

/* 추가(insert): 돈 넣기 */
static void insertMoney(Machine *m)
{
    char buf[16];
    int amount;

    printf("\n  사용 가능: 10000 / 5000 / 1000 / 500 / 100 / 50\n");
    for (;;) {
        if (!readInt("  넣을 돈 (0 = 그만 넣기): ", &amount) || amount == 0)
            return;

        int idx = acceptedIndex(amount);
        if (idx < 0) {
            printf("  사용할 수 없는 돈입니다. 그대로 돌려드립니다.\n");
            continue;
        }

        /* 화폐 인식: 일정 확률로 인식하지 못하고 그대로 돌려준다 */
        if (rand() % 100 < RECOGNITION_FAIL_PERCENT) {
            printf("  인식 불가: %s원을 인식하지 못했습니다. 그대로 돌려드립니다.\n",
                   won(amount, buf, sizeof buf));
            continue;
        }

        /* 넣은 돈은 결제 전까지 보류함에 둔다 */
        m->escrow[idx]++;
        m->balance += amount;
        printf("  현재 투입 금액: %s원\n", won(m->balance, buf, sizeof buf));
    }
}

/* 선택(select) -> 금액 확인 -> 결과(result) */
static void selectProduct(Machine *m)
{
    char buf[16], buf2[16], buf3[16];
    int no, buyCount;

    if (!readInt("\n  상품 번호 (1~20, 0 = 취소): ", &no) || no == 0)
        return;
    if (no < 1 || no > PRODUCT_COUNT) {
        printf("  없는 번호입니다.\n");
        return;
    }

    int r = (no - 1) / COLS;
    int c = (no - 1) % COLS;
    int stock = stockOf(m, r, c);

    if (stock == 0) {
        printf("  %s 은(는) 품절입니다.\n", productNames[r][c]);
        return;
    }

    printf("  %s (%s원), 남은 수량 %d개\n", productNames[r][c],
           won(m->price[r][c], buf, sizeof buf), stock);
    if (!readInt("  수량 (0 = 취소): ", &buyCount) || buyCount == 0)
        return;
    if (buyCount < 0 || buyCount > stock) {
        printf("  1~%d개 사이로 골라 주세요.\n", stock);
        return;
    }

    int total = m->price[r][c] * buyCount;

    /* 금액 확인: 부족 */
    if (m->balance < total) {
        printf("  %s원이 부족합니다. (필요 %s원 / 투입 %s원)\n",
               won(total - m->balance, buf, sizeof buf),
               won(total, buf2, sizeof buf2),
               won(m->balance, buf3, sizeof buf3));
        printf("  돈을 더 넣고 다시 골라 주세요.\n");
        return; /* 대기 */
    }

    /* 산 뒤에 남는 돈을 거스름돈으로 내줄 수 있어야 판다 */
    int plan[CHANGE_COUNT];
    if (!planChange(m, m->balance - total, 1, plan)) {
        printf("  거스름돈이 부족해서 판매할 수 없습니다.\n");
        printf("  다른 상품이나 수량을 고르거나, 반환해 주세요.\n");
        return;
    }

    /* 결제: 보류함의 돈이 금고로 들어간다 */
    moveEscrowToPay(m);
    checkLowPay(m);
    takeItems(m, r, c, buyCount); /* Count -= buyCount */
    m->soldCount[r][c] += buyCount;
    m->totalSales += total;
    m->balance -= total;

    printf("\n  >> %s x %d 나왔습니다. (결제 %s원)\n", productNames[r][c],
           buyCount, won(total, buf, sizeof buf));

    /* 금액 확인: 동일하면 결제로 끝, 초과면 대기 */
    if (m->balance == 0) {
        printf("  결제가 완료되었습니다.\n");
    } else if (litCount(m) > 0) {
        printf("  남은 금액 %s원. 불빛(●)이 들어온 상품을 더 고르거나,\n"
               "  3번(반환)을 눌러 거스름돈을 받으세요.\n",
               won(m->balance, buf, sizeof buf));
    } else {
        printf("  남은 금액 %s원으로 살 수 있는 상품이 없습니다.\n"
               "  돈을 더 넣거나 3번(반환)을 눌러 거스름돈을 받으세요.\n",
               won(m->balance, buf, sizeof buf));
    }
}

/* ───────────────────────── 관리자 기능 ───────────────────────── */

static void showStock(const Machine *m)
{
    printf("\n  ----- 재고 확인 (# = 상품, . = 빈 자리) -----\n");
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            printf("  [%2d] %-18s [", r * COLS + c + 1, productNames[r][c]);
            for (int d = 0; d < DEPTH; d++)
                putchar(m->slot[r][c][d] ? '#' : '.');
            printf("] %2d/%d\n", stockOf(m, r, c), DEPTH);
        }
    }
}

static void showSales(const Machine *m)
{
    char buf[16];
    int totalCount = 0;

    printf("\n  ----- 매출 확인 -----\n");
    printf("  번호  상품명              판매수   매출\n");
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            int sold = m->soldCount[r][c];
            totalCount += sold;
            printf("  [%2d] %-18s %4d개  %8s원\n", r * COLS + c + 1,
                   productNames[r][c], sold,
                   won(sold * m->price[r][c], buf, sizeof buf));
        }
    }
    printf("  ------------------------------------------\n");
    printf("  판매된 상품 개수: %d개\n", totalCount);
    printf("  전체 매출       : %s원\n", won(m->totalSales, buf, sizeof buf));
}

static void showPay(const Machine *m)
{
    char buf[16], buf2[16];
    int total = 0;

    printf("\n  ----- 거스름돈 재고 (adminMachinePay) -----\n");
    printf("  화폐       현재     처음\n");
    for (int i = 0; i < CHANGE_COUNT; i++) {
        int unit = changeUnits[i];
        int count = m->adminMachinePay[i];
        total += unit * count;
        printf("  %5s원  %4d%s   %4d%s%s\n", won(unit, buf, sizeof buf),
               count, unitWord(unit), initialPay[i], unitWord(unit),
               isLowPay(m, i) ? "   ! 10% 이하" : "");
    }
    printf("  ------------------------------------------\n");
    printf("  거스름돈 합계 : %s원\n", won(total, buf, sizeof buf));
    printf("  만 원권 보관함: %d장 (%s원)\n", m->cashbox10000,
           won(m->cashbox10000 * 10000, buf2, sizeof buf2));
}

static void resetMachine(Machine *m)
{
    int answer;

    printf("\n  재고를 다시 채우고, 가격을 새로 정하고, 매출을 0으로 만들고,\n");
    printf("  거스름돈을 처음 개수로 되돌립니다.\n");
    if (!readInt("  정말 초기화할까요? (1 = 예, 0 = 아니오): ", &answer) || answer != 1) {
        printf("  초기화를 취소했습니다.\n");
        return;
    }
    assignPrices(m);
    refillStock(m);
    clearSales(m);
    refillPay(m);
    printf("  자판기를 초기화했습니다.\n");
}

static void adminMode(Machine *m)
{
    int pin, menu;

    /* 손님 돈이 들어 있는 상태에서 재고·거스름돈을 건드리지 않게 막는다 */
    if (m->balance > 0) {
        printf("  투입된 돈을 먼저 반환해 주세요.\n");
        return;
    }

    if (!readInt("\n  관리자 비밀번호: ", &pin))
        return;
    if (pin != ADMIN_PIN) {
        printf("  비밀번호가 틀렸습니다.\n");
        return;
    }

    for (;;) {
        printf("\n  ===== 관리자 모드 =====\n");
        printf("  1. 재고 확인\n");
        printf("  2. 매출 확인\n");
        printf("  3. 거스름돈 재고 확인\n");
        printf("  4. 자판기 초기화\n");
        printf("  0. 나가기\n");
        if (!readInt("  선택: ", &menu) || menu == 0)
            return;

        switch (menu) {
        case 1: showStock(m); break;
        case 2: showSales(m); break;
        case 3: showPay(m); break;
        case 4: resetMachine(m); break;
        default: printf("  없는 메뉴입니다.\n");
        }
    }
}

/* ───────────────────────── main ───────────────────────── */

int main(void)
{
    Machine machine;
    char buf[16];
    int menu;

    srand((unsigned)time(NULL));
    initMachine(&machine);

    for (;;) {
        showProducts(&machine);
        printf(" 현재 투입 금액: %s원\n", won(machine.balance, buf, sizeof buf));
        printf(" 1. 돈 넣기   2. 상품 선택   3. 반환   9. 관리자   0. 종료\n");

        if (!readInt(" 선택: ", &menu))
            break;

        switch (menu) {
        case 1: insertMoney(&machine); break;
        case 2: selectProduct(&machine); break;
        case 3:
            if (machine.balance == 0)
                printf("  돌려드릴 돈이 없습니다.\n");
            returnMoney(&machine);
            break;
        case 9: adminMode(&machine); break;
        case 0:
            returnMoney(&machine);
            printf("\n  이용해 주셔서 감사합니다.\n");
            return 0;
        default: printf("  없는 메뉴입니다.\n");
        }
    }

    /* 입력이 끝났을 때도 남은 돈은 돌려준다 */
    returnMoney(&machine);
    return 0;
}
