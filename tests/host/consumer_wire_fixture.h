#ifndef __CONSUMER_WIRE_FIXTURE_H
#define __CONSUMER_WIRE_FIXTURE_H
#include "motion_wire.h"
uint8_t *TestWire_Transact(MotionWireCommand command, uint32_t boot, const uint8_t *payload, size_t length);
void TestWire_Advance(uint32_t duration_ms);
void TestWire_SetJoint1(int16_t position_cdeg);
void Test_ExerciseActionControl(void);
void Test_ExerciseBleRemote(void);
void Test_ExerciseBleChain(void);
void Test_ExerciseNoJ3(void);
#endif
