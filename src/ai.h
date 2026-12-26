#ifndef __AI_H__
#define __AI_H__

#include "defs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <SDL3/SDL.h>
float GetTime(Paddle paddle, Ball ball);
int CloseBall(Paddle paddle, Ball *balls);
void UpdateAI(Paddle *paddle, Ball *balls,int difficulty,defines def);

#endif
