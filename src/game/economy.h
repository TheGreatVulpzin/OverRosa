/* Stock prices, shops, player taxes and mission rewards. */
#ifndef SR_ECONOMY_H
#define SR_ECONOMY_H

#include <stdint.h>

void economysimulation(void);
void economy_carmarket(void);
void economy_gunmarket(void);
void playerbuystock(int player, int count);
void playersellstock(int player, int count);
void player_calcassets(int player);
void playerdeathtax(uint32_t player);
void playerteamkilltax(int player, int damage);
void logic_addteamcash(int team, int amount);
void logic_teammissioncomplete(int team, int mission);
void scenario_setmissioninactive(int scenario);
int scenario_getnumofmissions(int team);
/* Money that a mission of a mod gives to the account of a team. A negative one takes it back, and the price of the shares pays what is spent. */
void economy_mission_money(int team, int money);
/* Change the price of a share by a part of it. */
void economy_change_price(int team, float change);

#endif
