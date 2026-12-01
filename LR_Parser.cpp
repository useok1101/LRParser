#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>   // SetConsoleOutputCP (콘솔을 UTF-8로)

using namespace std;

/*
 * LR 파서 (교재 예제 8.10 문법, 그림 8.6 파싱 테이블)
 *
 * 생성규칙 (id -> a 로 대치)
 *   1. E -> E + T
 *   2. E -> T
 *   3. T -> T * F
 *   4. T -> F
 *   5. F -> ( E )
 *   6. F -> a
 *   7. E' -> E   (추가된 생성 규칙 : 이 규칙으로 reduce 되면 accept)
 *
 * 파싱 테이블 표현 (교재 8.7절)
 *   shift  : 이동할 상태 번호(양수)
 *   reduce : 생성 규칙 번호(음수)
 *   accept : 추가된 생성 규칙 번호(7)로 reduce  -> -7
 *   error  : 0
 *   추가된 생성 규칙은 원래 0번이지만 error(0)와 겹치므로
 *   사용자 규칙 번호보다 큰 7번을 할당한다.
 */

#define NO_SYMBOLS   9     // terminal 6개 + nonterminal 3개
#define NO_STATES    12
#define NO_RULES     6     // 사용자가 준 생성 규칙 수
#define ACCEPT_RULE  7     // 추가된 생성 규칙 번호
#define PS_SIZE      100   // 파싱 스택 크기
#define NO_STATE     -1    // reduce 직후, GOTO 로 상태가 정해지기 전

// ---------------- 심벌 ----------------
// terminal+nonterm #:   a  +  *  (  )  $  E  T  F
//                       0  1  2  3  4  5  6  7  8
const char symbolName[NO_SYMBOLS + 1] = "a+*()$ETF";

// ---------------- 생성 규칙 정보 ----------------
const int ruleLhs[NO_RULES + 1]    = { 0, 6, 6, 7, 7, 8, 8 };   // lhs 심벌 번호
const int ruleLength[NO_RULES + 1] = { 0, 3, 1, 3, 1, 3, 1 };   // rhs 길이

// ---------------- 파싱 테이블 ----------------
int parsingTable[NO_STATES][NO_SYMBOLS] =
{	/* terminal+nonterm #:	a	+	*	(	)	$		E	T	F	*/
	/* state 0  */	{		5,	0,	0,	4,	0,	0,		1,	2,	3	},
	/* state 1  */	{		0,	6,	0,	0,	0, -7,		0,	0,	0	},
	/* state 2  */	{		0, -2,	7,	0, -2, -2,		0,	0,	0	},
	/* state 3  */	{		0, -4, -4,	0, -4, -4,		0,	0,	0	},
	/* state 4  */	{		5,	0,	0,	4,	0,	0,		8,	2,	3	},
	/* state 5  */	{		0, -6, -6,	0, -6, -6,		0,	0,	0	},
	/* state 6  */	{		5,	0,	0,	4,	0,	0,		0,	9,	3	},
	/* state 7  */	{		5,	0,	0,	4,	0,	0,		0,	0, 10	},
	/* state 8  */	{		0,	6,	0,	0, 11,	0,		0,	0,	0	},
	/* state 9  */	{		0, -1,	7,	0, -1, -1,		0,	0,	0	},
	/* state 10 */	{		0, -3, -3,	0, -3, -3,		0,	0,	0	},
	/* state 11 */	{		0, -5, -5,	0, -5, -5,		0,	0,	0	}
};

// ---------------- 파싱 스택 ----------------
// 심벌 스택과 상태 스택을 하나의 스택 포인터 sp 로 병행 운영한다.
int sp;
int stateStack[PS_SIZE];
int symbolStack[PS_SIZE];

// ---------------- 전역 변수 ----------------
int    tokens[PS_SIZE];   // 입력 심벌 번호열 ($ 포함)
string input;             // 입력 문자열 ($ 포함) - 출력용
int    ip;                // 현재 입력 위치
int    step;              // 단계 번호
int    check;             // 0 : 진행 중, 1 : accept, -1 : reject
vector<int> rightParse;   // 우파스 (reduce 때 적용된 규칙 번호)
ostringstream out;        // 출력 내용 (화면 + 파일에 같이 쓰기 위함)

void shift(int state);
void reduce(int rule);
void GOTO();
void accept();
void error();
void Parse();

// 입력 문자 -> 심벌 번호 (문법에 없는 문자는 -1)
int symbolNumber(char c)
{
	for (int i = 0; i < 6; i++)
		if (symbolName[i] == c)
			return i;
	return -1;
}

void push(int symbol, int state)
{
	if (sp + 1 >= PS_SIZE) {
		cerr << "parsing stack overflow" << endl;
		exit(1);
	}
	++sp;
	symbolStack[sp] = symbol;
	stateStack[sp] = state;
}

// 교재 332쪽 형식 : 0E1+6T9
string stackToString()
{
	string s = to_string(stateStack[0]);
	for (int i = 1; i <= sp; i++) {
		s += symbolName[symbolStack[i]];
		if (stateStack[i] != NO_STATE)
			s += to_string(stateStack[i]);
	}
	return s;
}

// 한 단계를 표 형식으로 출력 (동작을 수행하기 전의 스택과 입력)
void printRow(const string& content, const string& output)
{
	out << left
		<< setw(6)  << step
		<< setw(20) << stackToString()
		<< setw(14) << input.substr(ip)
		<< setw(16) << content
		<< output << '\n';
	step++;
}

// shift : 심벌 스택에 토큰을, 상태 스택에 다음 상태를 저장
void shift(int state)
{
	printRow("shift " + to_string(state), "");
	push(tokens[ip], state);
	ip++;
}

// reduce : rhs 길이만큼 sp 를 조정한 후 lhs 를 심벌 스택에 저장
void reduce(int rule)
{
	printRow("reduce " + to_string(rule), to_string(rule));
	rightParse.push_back(rule);

	sp -= ruleLength[rule];
	push(ruleLhs[rule], NO_STATE);       // 상태는 다음 단계(GOTO)에서 결정
}

// GOTO : 제거된 후 드러난 상태와 lhs 를 보고 가는 상태를 상태 스택에 저장
void GOTO()
{
	int next = parsingTable[stateStack[sp - 1]][symbolStack[sp]];

	if (next <= 0) {                     // 올바른 테이블이면 발생하지 않음
		error();
		return;
	}
	printRow("GOTO " + to_string(next), "");
	stateStack[sp] = next;
}

void accept()
{
	printRow("accept", "");
	check = 1;
}

void error()
{
	printRow("error", "");
	check = -1;
}

// 구동 루틴 한 단계 : 현재 상태와 입력 심벌로 파싱 테이블을 조회
void Parse()
{
	// reduce 직후라면 GOTO 수행
	if (stateStack[sp] == NO_STATE) {
		GOTO();
		return;
	}

	int token = tokens[ip];
	int entry = (token < 0) ? 0 : parsingTable[stateStack[sp]][token];

	if (entry > 0)                     shift(entry);
	else if (entry == -ACCEPT_RULE)    accept();
	else if (entry < 0)                reduce(-entry);
	else                               error();
}

void runParser(const string& str)
{
	// 초기화
	input = str + "$";        // 끝 기호 $ 자동 추가
	if (input.size() > PS_SIZE) {
		cerr << "입력이 너무 깁니다." << endl;
		return;
	}
	for (size_t i = 0; i < input.size(); i++)
		tokens[i] = symbolNumber(input[i]);

	ip = 0;
	step = 0;
	check = 0;
	sp = 0;
	stateStack[0] = 0;        // 초기 상태 0
	symbolStack[0] = 0;       // (사용하지 않음)
	rightParse.clear();
	out.str("");
	out.clear();

	out << "입력 문자열 : " << str << "\n\n";
	// UTF-8 에서 한글은 3바이트라 setw 로는 칸이 맞지 않으므로 직접 공백을 넣는다.
	// (화면에서 한글은 2칸을 차지: 단계=4칸+2, 스택=4칸+16, 입력 심볼=9칸+5, 구문 분석 내용=14칸+2)
	out << "단계  "
		<< "스택                "
		<< "입력 심볼     "
		<< "구문 분석 내용  "
		<< "출력" << '\n';
	out << string(64, '-') << '\n';

	while (check == 0) {
		Parse();
	}

	out << string(64, '-') << '\n';
	if (check == 1) {
		out << "구문분석 결과: accept (우파스: ";
		for (size_t i = 0; i < rightParse.size(); i++) {
			if (i > 0) out << ' ';
			out << rightParse[i];
		}
		out << ")\n";
	}
	else {
		out << "구문분석 결과: reject\n";
	}
	out << "\n\n";
}

int main()
{
	// 소스를 /utf-8 옵션으로 컴파일하므로 문자열이 UTF-8 이다.
	// 콘솔도 UTF-8 로 맞춰야 화면의 한글이 깨지지 않는다.
	SetConsoleOutputCP(CP_UTF8);
	SetConsoleCP(CP_UTF8);

	ofstream file("LR_result.txt");   // 실행 결과 텍스트 파일 (UTF-8)
	string line;

	while (true) {
		cout << "문자열을 입력하시오 (종료: exit) : ";
		if (!getline(cin, line) || line == "exit")
			break;

		// 공백 제거
		string str;
		for (char c : line)
			if (c != ' ' && c != '\t' && c != '\r')
				str += c;
		if (str.empty())
			continue;

		runParser(str);

		cout << '\n' << out.str();
		file << out.str();
	}

	file.close();
	return 0;
}
