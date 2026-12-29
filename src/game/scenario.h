/* Mission sets, guards and traffic. */
#ifndef SR_SCENARIO_H
#define SR_SCENARIO_H

int scenario_armhuman(int human, int type, int mags);
int scenario_createcar(int type, int color, int road, int side, int lane, float dist);
int scenario_createguards(int building, int item_type, int expire);
void scenario_createtraffic2(int n);
int scenario_createchase(int item_type, int expire);
/* The same with another vehicle. "crew" is the count of guards beside the driver, or -1 for one to three by chance. "car" gets the vehicle. */
int scenario_createchase_in(int vehicle, int item_type, int expire, int crew, int *car);
void createmission_threeway(int unused, int n, const int *teams);
void createmission_transaction(int unused, int n, const int *teams);
int createmission_acquisition(int kind, int n, const int *teams);
void createscenario_world(void);

#endif
