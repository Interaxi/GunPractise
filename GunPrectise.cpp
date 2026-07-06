#include "raylib.h"
#include "raymath.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <ctime>
#include <string>
#include <sstream>
#include <vector>

// ================= 常量定义 =================
const int SCREEN_WIDTH = 1280;
const int SCREEN_HEIGHT = 768;
const float TARGET_SPAWN_RADIUS = 200.0f;
const float TARGET_INITIAL_RADIUS = 30.0f;
const float TARGET_MIN_RADIUS = 10.0f;
const float TARGET_SHRINK_FACTOR = 0.9f;
const float TARGET_DISPLAY_TIME = 1.1f;
const float MIN_SPAWN_TIME = 2.0f;
const float MAX_SPAWN_TIME = 4.0f;
const int SCORE_PER_HIT = 100;
const float MOUSE_SENSITIVITY = 0.8f;
const float HIT_THRESHOLD = 25.0f;
const float BUTTON_SLIDE_DURATION = 0.5f;
const float BUTTON_STAGGER_DELAY = 0.2f;
const float RECOIL_DISTANCE = 150.0f;
const float RECOIL_PHASE1_TIME = 0.2f;
const float RECOIL_PHASE2_TIME = 0.1f;
const float RECOIL_RETURN_TIME = 0.2f;
const float RECOIL_TOTAL_TIME = RECOIL_PHASE1_TIME + RECOIL_PHASE2_TIME + RECOIL_RETURN_TIME;
const float MISSED_DISPLAY_TIME = 0.3f;   // 新增：未命中后目标保留时间

enum GameState { STATE_MENU, STATE_PRACTICE, STATE_PAUSED };

struct Button {
	Rectangle bounds = {0, 0, 0, 0};
	std::string text = "";
	Color color = DARKBLUE;
	Color hoverColor = BLUE;
	float slideProgress = 0.0f;
	float targetX = 0.0f;
	float startX = 0.0f;
	
	void UpdateSlide(float deltaTime, float delay) {
		if (slideProgress < 1.0f) {
			slideProgress += deltaTime / BUTTON_SLIDE_DURATION;
			if (slideProgress > 1.0f) slideProgress = 1.0f;
			if (slideProgress < delay) { bounds.x = startX; return; }
			float actualProgress = (slideProgress - delay) / (1.0f - delay);
			if (actualProgress < 0) actualProgress = 0;
			if (actualProgress > 1.0f) actualProgress = 1.0f;
			float t = actualProgress;
			t = t * t * (3.0f - 2.0f * t);
			bounds.x = startX + (targetX - startX) * t;
		}
	}
	bool IsHovered() const {
		Vector2 mousePos = GetMousePosition();
		return CheckCollisionPointRec(mousePos, bounds);
	}
	void Draw() const {
		Color drawColor = IsHovered() ? hoverColor : color;
		DrawRectangleRec(bounds, drawColor);
		DrawRectangleLinesEx(bounds, 2, WHITE);
		int fontSize = 20;
		Vector2 textSize = MeasureTextEx(GetFontDefault(), text.c_str(), fontSize, 1);
		Vector2 textPos = { bounds.x + (bounds.width - textSize.x) * 0.5f, bounds.y + (bounds.height - textSize.y) * 0.5f };
		DrawTextEx(GetFontDefault(), text.c_str(), textPos, fontSize, 1, WHITE);
	}
};

struct Target {
	Vector2 position = {0, 0};
	float radius = TARGET_INITIAL_RADIUS;
	Color color = RED;
	float displayTimer = 0.0f;
	bool isActive = false;
	bool isHit = false;
	
	// 后坐力相关
	float recoilProgress = 0.0f;
	float recoilOffset = 0.0f;
	bool inRecoil = false;
	Vector2 originalPosition = {0, 0};
	
	// 新增：未命中状态
	bool isMissed = false;
	float missedTimer = 0.0f;
	
	void Reset() {
		radius = TARGET_INITIAL_RADIUS;
		color = RED;
		displayTimer = TARGET_DISPLAY_TIME;
		isActive = false;
		isHit = false;
		recoilProgress = 0.0f;
		recoilOffset = 0.0f;
		inRecoil = false;
		isMissed = false;
		missedTimer = 0.0f;
	}
	
	void StartRecoil() {
		recoilProgress = 0.0f;
		recoilOffset = 0.0f;
		inRecoil = true;
		originalPosition = position;
	}
	
	void UpdateRecoil(float deltaTime, Vector2 cameraOffset) {
		if (!inRecoil) return;
		recoilProgress += deltaTime / RECOIL_TOTAL_TIME;
		if (recoilProgress <= 1.0f) {
			if (recoilProgress < RECOIL_PHASE1_TIME / RECOIL_TOTAL_TIME) {
				float t = recoilProgress / (RECOIL_PHASE1_TIME / RECOIL_TOTAL_TIME);
				t = t * t;
				recoilOffset = t * RECOIL_DISTANCE;
			} else if (recoilProgress < (RECOIL_PHASE1_TIME + RECOIL_PHASE2_TIME) / RECOIL_TOTAL_TIME) {
				float t = (recoilProgress - RECOIL_PHASE1_TIME / RECOIL_TOTAL_TIME) / (RECOIL_PHASE2_TIME / RECOIL_TOTAL_TIME);
				t = 1.0f - (1.0f - t) * (1.0f - t);
				recoilOffset = (1.0f - t) * RECOIL_DISTANCE;
			} else {
				float t = (recoilProgress - (RECOIL_PHASE1_TIME + RECOIL_PHASE2_TIME) / RECOIL_TOTAL_TIME) / (RECOIL_RETURN_TIME / RECOIL_TOTAL_TIME);
				t = t * t;
				recoilOffset = -t * RECOIL_DISTANCE;
			}
			float currentScreenY = position.y + cameraOffset.y + recoilOffset;
			float originalScreenY = originalPosition.y + cameraOffset.y;
			if (currentScreenY <= originalScreenY) {
				inRecoil = false;
				recoilOffset = 0.0f;
			}
		} else {
			inRecoil = false;
			recoilOffset = 0.0f;
		}
	}
	
	Vector2 GetScreenPosition(Vector2 cameraOffset) const {
		Vector2 screenPos = { position.x + cameraOffset.x, position.y + cameraOffset.y };
		if (inRecoil) screenPos.y += recoilOffset;
		return screenPos;
	}
};

class ShootingGame {
private:
	GameState currentState = STATE_MENU;
	GameState previousState = STATE_MENU;
	int score = 0;
	bool mouseHidden = false;
	Target currentTarget;
	float spawnTimer = 0.0f;
	float timeToNextSpawn = 0.0f;
	Vector2 cameraOffset = {0, 0};
	Texture2D crosshairTexture = {0};
	float mouseSensitivity = MOUSE_SENSITIVITY;
	bool isFirstFrame = true;
	bool tabKeyPressed = false;
	bool isInitialized = false;
	
	std::vector<Button> menuButtons;
	std::vector<Button> pauseButtons;
	float menuAnimationTimer = 0.0f;
	float pauseAnimationTimer = 0.0f;
	
public:
	ShootingGame() {
		SetTraceLogLevel(LOG_NONE);
		InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Shooting Practice Game");
		SetTargetFPS(60);
		SetExitKey(KEY_NULL);
		isInitialized = true;
		InitButtons();
	}
	
	~ShootingGame() {
		if (isInitialized) {
			if (crosshairTexture.id != 0) UnloadTexture(crosshairTexture);
			CloseWindow();
		}
	}
	
	void InitButtons() {
		float bw = 200.0f, bh = 50.0f;
		float cx = SCREEN_WIDTH/2.0f - bw/2.0f;
		Button sb; sb.bounds = {cx, SCREEN_HEIGHT/2.0f - 70.0f, bw, bh}; sb.text = "Start Practice"; sb.targetX = cx; sb.startX = -bw; sb.bounds.x = sb.startX; menuButtons.push_back(sb);
		Button eb; eb.bounds = {cx, SCREEN_HEIGHT/2.0f + 0.0f, bw, bh}; eb.text = "Exit"; eb.targetX = cx; eb.startX = -bw; eb.bounds.x = eb.startX; menuButtons.push_back(eb);
		
		float pcx = SCREEN_WIDTH/2.0f - bw/2.0f;
		Button rb; rb.bounds = {pcx, SCREEN_HEIGHT/2.0f - 90.0f, bw, bh}; rb.text = "Resume"; rb.targetX = pcx; rb.startX = -bw; rb.bounds.x = rb.startX; pauseButtons.push_back(rb);
		Button mb; mb.bounds = {pcx, SCREEN_HEIGHT/2.0f - 20.0f, bw, bh}; mb.text = "Back to Menu"; mb.targetX = pcx; mb.startX = -bw; mb.bounds.x = mb.startX; pauseButtons.push_back(mb);
	}
	
	void ResetButtonAnimation() {
		for (auto& b : menuButtons) { b.slideProgress = 0.0f; b.bounds.x = b.startX; }
		for (auto& b : pauseButtons) { b.slideProgress = 0.0f; b.bounds.x = b.startX; }
		menuAnimationTimer = 0.0f; pauseAnimationTimer = 0.0f;
	}
	
	void InitGame() {
		score = 0; mouseHidden = false; cameraOffset = {0,0};
		currentTarget.Reset(); spawnTimer = 0.0f;
		isFirstFrame = true; tabKeyPressed = false;
		ShowCursor();
		timeToNextSpawn = MIN_SPAWN_TIME + ((float)rand()/RAND_MAX)*(MAX_SPAWN_TIME-MIN_SPAWN_TIME);
		LoadResources();
	}
	
	void LoadResources() {
		if (crosshairTexture.id == 0) {
			crosshairTexture = LoadTexture("img/space.png");
			if (crosshairTexture.id == 0) {
				Image img = GenImageColor(64,64,BLANK);
				for (int i=0;i<64;i++) { ImageDrawPixel(&img,32,i,RED); ImageDrawPixel(&img,i,32,RED); }
				for (int i=30;i<=34;i++) for (int j=30;j<=34;j++) ImageDrawPixel(&img,i,j,RED);
				crosshairTexture = LoadTextureFromImage(img); UnloadImage(img);
			}
		}
	}
	
	void ResetGame() { InitGame(); }
	
	void Run() {
		if (!isInitialized) return;
		srand((unsigned)time(NULL));
		InitGame();
		while (!WindowShouldClose()) { Update(); BeginDrawing(); Draw(); EndDrawing(); }
	}
	
private:
	void Update() {
		switch (currentState) {
			case STATE_MENU: UpdateMenu(); break;
			case STATE_PRACTICE: UpdatePractice(); break;
			case STATE_PAUSED: UpdatePaused(); break;
		}
		if (currentState != previousState) {
			if (currentState==STATE_MENU||currentState==STATE_PAUSED) ResetButtonAnimation();
			previousState = currentState;
		}
		float dt = GetFrameTime();
		if (currentState==STATE_MENU) {
			menuAnimationTimer += dt;
			for (size_t i=0;i<menuButtons.size();i++) menuButtons[i].UpdateSlide(dt, BUTTON_STAGGER_DELAY*i);
		} else if (currentState==STATE_PAUSED) {
			pauseAnimationTimer += dt;
			for (size_t i=0;i<pauseButtons.size();i++) pauseButtons[i].UpdateSlide(dt, BUTTON_STAGGER_DELAY*i);
		}
	}
	
	void Draw() {
		ClearBackground(RAYWHITE);
		switch (currentState) {
			case STATE_MENU: DrawMenu(); break;
			case STATE_PRACTICE: DrawPractice(); break;
			case STATE_PAUSED: DrawPractice(); DrawPauseMenu(); break;
		}
		if (currentState==STATE_PRACTICE) {
			std::string fps = "FPS: "+std::to_string(GetFPS());
			DrawText(fps.c_str(), SCREEN_WIDTH-150, 20, 20, BLACK);
		}
	}
	
	void UpdateMenu() {
		if (mouseHidden) { ShowCursor(); mouseHidden=false; }
		if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
			for (size_t i=0;i<menuButtons.size();i++) {
				if (menuButtons[i].IsHovered()) {
					if (i==0) {
						currentState = STATE_PRACTICE; ResetGame();
						HideCursor(); mouseHidden=true;
						SetMousePosition(SCREEN_WIDTH/2,SCREEN_HEIGHT/2); isFirstFrame=true;
					} else if (i==1) CloseWindow();
					break;
				}
			}
		}
	}
	
	void UpdateCamera() {
		if (!mouseHidden) return;
		Vector2 md = GetMouseDelta();
		if (isFirstFrame) { isFirstFrame=false; return; }
		cameraOffset.x -= md.x*mouseSensitivity; cameraOffset.y -= md.y*mouseSensitivity;
		float mo = TARGET_SPAWN_RADIUS;
		if (cameraOffset.x>mo) cameraOffset.x=mo; if (cameraOffset.x<-mo) cameraOffset.x=-mo;
		if (cameraOffset.y>mo) cameraOffset.y=mo; if (cameraOffset.y<-mo) cameraOffset.y=-mo;
		SetMousePosition(SCREEN_WIDTH/2,SCREEN_HEIGHT/2);
	}
	
	void UpdatePractice() {
		bool tab = IsKeyPressed(KEY_TAB);
		if (tab && !tabKeyPressed) {
			currentState=STATE_PAUSED; mouseHidden=false; ShowCursor(); tabKeyPressed=true; return;
		} else if (!tab) tabKeyPressed=false;
		
		UpdateCamera();
		
		if (!currentTarget.isActive) {
			spawnTimer += GetFrameTime();
			if (spawnTimer >= timeToNextSpawn) {
				cameraOffset = {0,0};   // 每次目标出现前重置摄像机
				SpawnTarget();
				spawnTimer = 0.0f;
			}
		}
		
		if (currentTarget.isActive) UpdateTarget();
		
		// 修改：按下左键时，无论是否瞄准，先触发后坐力，再执行命中检测
		if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && mouseHidden && currentTarget.isActive) {
			currentTarget.StartRecoil();   // 总是触发后坐力
			CheckHit();                    // 然后执行命中检测（内部会处理分数和状态）
		}
	}
	
	void UpdateTarget() {
		if (!currentTarget.isActive) return;
		float dt = GetFrameTime();
		if (currentTarget.inRecoil) currentTarget.UpdateRecoil(dt, cameraOffset);
		
		// 处理未命中计时器
		if (currentTarget.isMissed) {
			currentTarget.missedTimer -= dt;
			if (currentTarget.missedTimer <= 0.0f) {
				currentTarget.isActive = false;
				score = 0;               // 清空分数
			}
			return;  // 未命中期间不更新显示计时器
		}
		
		if (!currentTarget.isHit) {
			currentTarget.displayTimer -= dt;
			if (currentTarget.displayTimer <= 0) {
				currentTarget.isActive = false;
				score = 0;
			}
		} else {
			currentTarget.displayTimer -= dt;
			if (currentTarget.displayTimer <= 0) currentTarget.isActive = false;
		}
	}
	
	void UpdatePaused() {
		bool tab = IsKeyPressed(KEY_TAB);
		if (tab && !tabKeyPressed) {
			currentState=STATE_PRACTICE; mouseHidden=true; HideCursor();
			SetMousePosition(SCREEN_WIDTH/2,SCREEN_HEIGHT/2); isFirstFrame=true; tabKeyPressed=true;
		} else if (!tab) tabKeyPressed=false;
		
		if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
			for (size_t i=0;i<pauseButtons.size();i++) {
				if (pauseButtons[i].IsHovered()) {
					if (i==0) {
						currentState=STATE_PRACTICE; mouseHidden=true; HideCursor();
						SetMousePosition(SCREEN_WIDTH/2,SCREEN_HEIGHT/2); isFirstFrame=true;
					} else if (i==1) { currentState=STATE_MENU; mouseHidden=false; ShowCursor(); }
					break;
				}
			}
		}
	}
	
	void DrawMenu() {
		DrawText("Shooting Practice Game", SCREEN_WIDTH/2-200, 180, 40, DARKBLUE);
		for (const auto& b : menuButtons) b.Draw();
	}
	
	void DrawPractice() {
		if (currentTarget.isActive) {
			Vector2 sp = currentTarget.GetScreenPosition(cameraOffset);
			DrawCircleV(sp, currentTarget.radius, currentTarget.color);
			DrawCircleLines((int)sp.x,(int)sp.y, currentTarget.radius, BLACK);
			DrawCircleV(sp, 3, BLACK);
			if (!currentTarget.isHit && !currentTarget.isMissed) {
				std::string t = "Time: "+std::to_string((int)(currentTarget.displayTimer*10)/10.0f)+"s";
				DrawText(t.c_str(), sp.x-30, sp.y-60, 20, DARKGRAY);
			}
		}
		if (crosshairTexture.id!=0) {
			float x = SCREEN_WIDTH/2.0f-crosshairTexture.width/2.0f, y = SCREEN_HEIGHT/2.0f-crosshairTexture.height/2.0f;
			DrawTexture(crosshairTexture, x, y, WHITE);
		} else {
			int cs=20,cx=SCREEN_WIDTH/2,cy=SCREEN_HEIGHT/2;
			DrawLine(cx-cs,cy,cx+cs,cy,RED); DrawLine(cx,cy-cs,cx,cy+cs,RED);
			DrawCircle(cx,cy,3,RED);
		}
		std::string sc = "Score: "+std::to_string(score);
		DrawText(sc.c_str(), SCREEN_WIDTH-200, 20, 30, BLACK);
		DrawText("Press TAB to pause", 20, 20, 20, DARKGRAY);
		std::string off = "Offset: ("+std::to_string((int)cameraOffset.x)+","+std::to_string((int)cameraOffset.y)+")";
		DrawText(off.c_str(), 20, 45, 18, DARKGRAY);
	}
	
	void DrawPauseMenu() {
		DrawRectangle(0,0,SCREEN_WIDTH,SCREEN_HEIGHT, (Color){0,0,0,150});
		DrawText("Game Paused", SCREEN_WIDTH/2-100, SCREEN_HEIGHT/2-140, 40, WHITE);
		for (const auto& b : pauseButtons) b.Draw();
		DrawText("Press TAB to continue", SCREEN_WIDTH/2-130, SCREEN_HEIGHT/2+80, 22, WHITE);
	}
	
	void SpawnTarget() {
		Vector2 c = {SCREEN_WIDTH/2.0f, SCREEN_HEIGHT/2.0f};
		float a = ((float)rand()/RAND_MAX)*2*PI, d = ((float)rand()/RAND_MAX)*TARGET_SPAWN_RADIUS;
		currentTarget.position = {c.x+cosf(a)*d, c.y+sinf(a)*d};
		currentTarget.radius = TARGET_INITIAL_RADIUS; currentTarget.color = RED;
		currentTarget.displayTimer = TARGET_DISPLAY_TIME; currentTarget.isActive = true;
		currentTarget.isHit = false; currentTarget.inRecoil = false;
		currentTarget.recoilProgress = 0; currentTarget.recoilOffset = 0;
		currentTarget.isMissed = false; currentTarget.missedTimer = 0;
		timeToNextSpawn = MIN_SPAWN_TIME + ((float)rand()/RAND_MAX)*(MAX_SPAWN_TIME-MIN_SPAWN_TIME);
	}
	
	void CheckHit() {
		if (!currentTarget.isActive || currentTarget.isHit) return;
		Vector2 sp = currentTarget.GetScreenPosition(cameraOffset);
		Vector2 ap = {SCREEN_WIDTH/2.0f, SCREEN_HEIGHT/2.0f};
		float dist = Vector2Distance(ap, sp);
		if (dist <= HIT_THRESHOLD) {
			// 命中
			currentTarget.isHit = true;
			currentTarget.color = GREEN;
			score += SCORE_PER_HIT;
			currentTarget.radius *= TARGET_SHRINK_FACTOR;
			if (currentTarget.radius < TARGET_MIN_RADIUS) currentTarget.radius = TARGET_MIN_RADIUS;
			currentTarget.displayTimer = TARGET_DISPLAY_TIME;
		} else {
			// 未命中：设置未命中状态，保留目标一段时间以显示后坐力
			currentTarget.isMissed = true;
			currentTarget.missedTimer = MISSED_DISPLAY_TIME;
			// 分数将在计时器结束时清零，现在不清零以便玩家看到分数变化
		}
	}
};

int main() {
	ShootingGame game;
	game.Run();
	return 0;
}
