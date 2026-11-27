#ifndef FUNCTIONS_H
#define FUNCTIONS_H

/* Requires finite A < B and 0 < e <= (double)B - A.
 * Returns NAN for invalid arguments or a step too small to advance x. */
float SinIntegral(float A, float B, float e);
int GCF(int A, int B);

#endif
