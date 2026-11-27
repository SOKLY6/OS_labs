#ifndef FUNCTIONS_H
#define FUNCTIONS_H

/* Requires finite A != B and 0 < e <= fabs((double)B - A).
 * Reversing the integration bounds reverses the sign of the result.
 * Returns NAN for invalid arguments or a step too small to advance x. */
float SinIntegral(float A, float B, float e);
int GCF(int A, int B);

#endif
