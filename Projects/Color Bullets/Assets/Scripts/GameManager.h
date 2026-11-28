#pragma once
#include "SerializableScript.h"
#include "Logger.h"
#include "UIText.h"
#include "UIButton.h"
#include "PlayerPrefs.h"
#include "Events.h"

class GameManager : public SerializableScript
{
public:
    Action<int> OnGameStateChanged;
    bool Init() override
    {
        Field("scoreText", scoreText);
        Field("player", player);
        Field("score", score);
        Field("finalScore", finalScoreText);
        Field("environment", environment);
        Field("GameState", gameState);
        Field("startUI", startUI);
        Field("endUI", endUI);
        Field("playButton", playButton);
        Field("playAgainButton", playAgainButton);
        Field("mainMenuButton", mainMenuButton);
        Field("highScore", highScore);  
        Field("highScoreText", highScoreText);
        return true;
    }

    void Awake() override
    {
        if(PlayerPrefs::get().HasKey("highScore"))
            highScore = PlayerPrefs::get().GetInt("highScore");


        if (scoreText)
            scoreText->SetText("Score: 0");

        if (playButton)
            playButton->AddOnClick([this]()
                                   { SetGameState(1); });

        if (mainMenuButton)
            mainMenuButton->AddOnClick([this]()
                                       { SetGameState(0); });

        if (playAgainButton)
            playAgainButton->AddOnClick([this]()
                                        { 
            score = 0;
            if (scoreText)
                scoreText->SetText("Score: 0");
            SetGameState(1); });

        SetGameState(0);
    }

    void SetGameState(int _gameState);

    void AddToScore(int score);
    int GetGameState() {return gameState; }

private:
    // References to other entities: handles, so they read as empty once
    // destroyed instead of dangling.
    Handle<UIText> scoreText;
    Handle<UIText> finalScoreText;
    Handle<UIText> highScoreText;

    Handle<UIButton> playButton;
    Handle<UIButton> mainMenuButton;
    Handle<UIButton> playAgainButton;

    Handle<Entity> player;
    Handle<Entity> environment;
    Handle<Entity> startUI;
    Handle<Entity> endUI;

    int gameState;
    std::vector<int> ExampleSerializedVector;
    std::vector<bool> BoolsList;
    int score = 0;
    int highScore = 0;
};