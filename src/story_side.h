/* v3.0: the five money chapters of the main story and the side stories, one per district. Included once, from game.c,
   after story_acts.h. Places are given in per cent of a district's outline box: DT(district, east, north).
   Dialogue lines are at most 35 characters (tools/mission_test.c checks). */
#define DT(d, u, v) 2000 + (d) * 200 + (u), (v)
#define HTS(u, v) DT(NM_D_HEIGHTS, u, v)
#define DWN(u, v) DT(NM_D_DOWNTOWN, u, v)
#define OLD(u, v) DT(NM_D_OLDTOWN, u, v)
#define IND(u, v) DT(NM_D_INDUSTRIAL, u, v)
#define BRK(u, v) DT(NM_D_BROOKSIDE, u, v)
#define SEA(u, v) DT(NM_D_SEASIDE, u, v)
#define CLF(u, v) DT(NM_D_CLIFFSIDE, u, v)
#define GUL(u, v) DT(NM_D_GULL, u, v)

/* =========================================================== the main story's money chapters */
static const Page q_friday[] = {
    { "MORAN", "IT'S FRIDAY. $2,500 OF ROMAN'S", "DEBT, ON THE TABLE. GOOD BOY." },
    { "NIKO", "$7,500 LEFT.", 0 },
    { "MORAN", "TEN. THE HOSPITAL CALLED ME ABOUT", "HIS BILL, SO I BOUGHT THAT TOO." },
    { "MORAN", "TAKE THE ENVELOPE TO MY COUNTING", "ROOM. DON'T STOP FOR COFFEE." } };
static const Step s_friday[] = {
    S_GO(F_CAR, OLD(75, 70), 0, "TAKE THE ENVELOPE ACROSS TOWN", "TO MORAN'S COUNTING ROOM"),
    S_HUNT(1, F_LOSE, CAR_MUSCLE_ORANGE, "THE KINGS WANT THAT ENVELOPE", "LOSE THEM OR WRECK THEM"),
    S_GO(F_CAR | F_LOSE, OLD(30, 35), 0, "NOW DROP IT AT THE COUNTING ROOM", 0),
    S_SAY(5) };

static const Page q_press[] = {
    { "DEE", "THEY BURNED THE GAZETTE. THEY", "DIDN'T BURN ME." },
    { "DEE", "AN OLD PRINTER IN THE PORT SELLS", "HIS PRESS FOR $25,000. CASH." },
    { "NIKO", "THAT IS MOST OF WHAT I HAVE.", 0 },
    { "DEE", "PRYCE OWNS EVERY OTHER PRESS IN", "TOWN. THIS ONE WOULD BE OURS." } };
static const Step s_press[] = {
    S_CAR(CAR_BOXTRUCK_WHITE, IND(35, 60), 1, "PICK UP THE PRESS IN THE PORT", "IT'S ALREADY ON THE TRUCK"),
    S_HUNT(2, F_LOSE, CAR_SEDAN_SILVER, "PRYCE'S PEOPLE SAW YOU LOAD UP", "SHAKE THEM"),
    S_DROP(F_LOSE, SHOPPOS, 0, "HIDE IT AT ROMAN'S AUTO", 0),
    S_SAY(6) };

static const Page q_lawyer[] = {
    { "VIVIAN", "FORGED DEEDS. A HUNDRED FAMILIES.", "I CAN WIN THIS. IN COURT." },
    { "VIVIAN", "FILING FEES, EXPERTS, A JUDGE WHO", "ISN'T EDGAR'S. $40,000 UP FRONT." },
    { "NIKO", "YOU WERE MARRIED TO PRYCE.", 0 },
    { "VIVIAN", "NINE YEARS. I'D DO IT FOR FREE,", "BUT THE COURTHOUSE WON'T." } };
static const Step s_lawyer[] = {
    S_GO(F_CAR, DWN(60, 40), 150, "GET THE PAPERS TO THE COURTHOUSE", "BEFORE IT CLOSES"),
    S_SPOT(DWN(64, 44), "FILE THE CASE", "STAMPED. IT'S OFFICIAL"),
    S_KILL(3, F_HERE, PED_SUIT, DWN(62, 50), 110, "PRYCE SENT HIS OWN LAWYERS", "THESE ONES CARRY GUNS"),
    S_HEAT(2, "LOSE THE COPS", 0),
    S_SAY(7) };

static const Page q_keys[] = {
    { "MARTA", "THE HIDEOUT'S GONE AND BLACKLINE", "IS WATCHING ROMAN'S ROOM." },
    { "MARTA", "YOU BOUGHT A PLACE. DOES ANYONE", "KNOW ABOUT IT?" },
    { "NIKO", "ONLY THE MAN WHO TOOK MY MONEY.", 0 },
    { "MARTA", "THEN IT'S DEE'S PLACE TOO, FOR A", "WHILE. SHE SNORES. GOOD LUCK." } };
static const Step s_keys[] = {
    S_PICKUP(PED_DEE, DWN(25, 30), 0, "PICK UP DEE DOWNTOWN", 0),
    S_HUNT(2, F_LOSE, CAR_SUV_BLACK, "BLACKLINE HAS SEEN HER", "NOBODY FOLLOWS YOU HOME"),
    S_GO(F_CAR | F_LOSE, HOMEPOS, 0, "TAKE DEE TO YOUR SAFEHOUSE", 0),
    S_SAY(8) };

static const Page q_chest[] = {
    { "KANE", "YOU WANT AN ISLAND. ISLANDS TAKE", "BOATS, VESTS AND BULLETS." },
    { "KANE", "MY PEOPLE BRING THEMSELVES. THE", "REST IS $45,000. I ASKED NICELY." },
    { "NIKO", "ROMAN'S SHOP IS WORTH LESS.", 0 },
    { "KANE", "THIS WAS NEVER ABOUT THE SHOP.", "EVERYBODY KNOWS THAT BUT YOU." } };
static const Step s_chest[] = {
    S_CAR(CAR_VAN80, CLF(50, 45), 1, "COLLECT THE VAN OF GUNS", "ON THE CLIFFSIDE"),
    S_HUNT(2, 0, CAR_SUV_BLACK, "BLACKLINE WANTS IT BACK", "WRECK THEM"),
    S_HEAT(3, "NOW THE COPS WANT IT TOO", 0),
    S_DROP(F_LOSE, IND(70, 40), 0, "TAKE IT TO KANE IN THE PORT", 0) };

/* =========================================================== BROOKSIDE: Halyna's bakery (from Niko's home town) */
static const Page b1[] = {
    { "HALYNA", "THAT ACCENT. YOU'RE FROM ODESA.", "SIT. EAT. YOU'RE TOO THIN." },
    { "HALYNA", "I FED YOUR COUSIN HIS FIRST YEAR", "HERE. NOW I CAN'T PAY MY DRIVER." },
    { "NIKO", "I HAVE A CAR.", 0 },
    { "HALYNA", "FIVE CAKES. THEY MUST ARRIVE AS", "CAKES." } };
static const Step k1[] = { S_ROUNDS(5, F_CAR, 9, "DELIVER HALYNA'S CAKES", "SLOW DOWN AT EACH STOP"), S_GO(F_CAR, BRK(45, 50), 0, "GO BACK TO THE BAKERY", 0) };
static const Page b2[] = {
    { "HALYNA", "TWO BOYS CAME. EVERY SHOP ON THE", "STREET PAYS, THEY SAY. INSURANCE." },
    { "NIKO", "AGAINST WHAT?", 0 },
    { "HALYNA", "AGAINST THE TWO BOYS.", "THEY'RE OUTSIDE THE BUTCHER NOW." } };
static const Step k2[] = {
    S_KILL(3, 0, PED_RED, BRK(60, 35), 100, "TEACH THE COLLECTORS MANNERS", 0),
    S_CHASE(F_BAIL, CAR_HATCH5_RED, BRK(50, 40), 260, "ONE GOT AWAY WITH THE MONEY", "RIDE HIS BUMPER"),
    S_GO(F_FOOT, DYN, 0, "TAKE THE BAG FROM THE CAR", 0),
    S_GO(F_LOSE | F_CAR, BRK(45, 50), 0, "BRING IT BACK TO THE STREET", 0) };
static const Page b3[] = {
    { "HALYNA", "THEY COME TONIGHT, ALL OF THEM.", "EVERY OTHER SHOP HAS CLOSED." },
    { "NIKO", "AND YOU?", 0 },
    { "HALYNA", "I HAVE BREAD IN THE OVEN.", 0 } };
static const Step k3[] = {
    S_GIVE(3, 24), S_GO(F_CAR, BRK(45, 50), 60, "GET TO THE BAKERY", 0),
    S_DEFEND(4, PED_RED, BRK(45, 50), "DEFEND THE BAKERY", "FOUR WAVES"), S_HEAT(1, "LOSE THE COPS", 0) };
static const Page b4[] = {
    { "HALYNA", "THEIR BOSS IS A LANDLORD. HE SELLS", "BUILDINGS TO A MAN NAMED PRYCE." },
    { "NIKO", "OF COURSE HE DOES.", 0 },
    { "HALYNA", "HE KEEPS OUR LEASES IN HIS CAR.", "I WOULD LIKE THEM BACK, PLEASE." } };
static const Page b4a[] = {
    { "HALYNA", "THE CORNER MART NEEDS AN OWNER WHO", "DOESN'T SCARE. HERE. IT'S YOURS." },
    { "NIKO", "HALYNA, I CAN'T TAKE A STORE.", 0 },
    { "HALYNA", "IT PAYS YOU. YOU EAT HERE. THAT", "IS HOW A STREET WORKS." } };
static const Step k4[] = {
    S_CHASE(F_BAIL, CAR_LUXURY_BLACK, BRK(65, 60), 260, "CATCH THE LANDLORD'S CAR", "RIDE HIS BUMPER"),
    S_KEEPCAR("TAKE HIS CAR. THE LEASES ARE IN IT", 0),
    S_HUNT(2, 0, CAR_MUSCLE_SILVER, "HIS MEN WANT IT BACK", "WRECK THEM"),
    S_DROP(F_LOSE, BRK(45, 50), 0, "BRING HALYNA THE LEASES", 0) };

/* =========================================================== INDUSTRIAL: Marta's list (Roman's hospital bill) */
static const Page i1[] = {
    { "MARTA", "ROMAN'S BILL CAME. EACH ARM COSTS", "MORE THAN THE SHOP MAKES." },
    { "MARTA", "I KNOW A MAN WITH A SHIP AND A", "LIST OF CARS. NO QUESTIONS." },
    { "NIKO", "DOES ROMAN KNOW?", 0 },
    { "MARTA", "ROMAN KNOWS HIS ARMS WORK. FIRST", "ONE: A SILVER FAMILY WAGON." } };
static const Step n1[] = {
    S_CAR(CAR_SEDAN_BLUE, SEA(40, 50), 1, "FIND THE WAGON IN SEASIDE", 0),
    S_DROP(F_LOSE, IND(55, 65), 0, "DRIVE IT TO THE SHIP", "IN THE PORT") };
static const Page n2p[] = {
    { "MARTA", "TWO MORE. AN OFF-ROADER AND A", "TAXI. DON'T ASK ME WHO WANTS IT." },
    { "NIKO", "WHO WANTS A TAXI?", 0 },
    { "MARTA", "I JUST TOLD YOU NOT TO ASK.", 0 } };
static const Step n2[] = {
    S_CAR(CAR_SUV_BLACK, HTS(55, 45), 1, "THE OFF-ROADER IS IN THE HEIGHTS", 0),
    S_DROP(F_LOSE, IND(55, 65), 0, "DRIVE IT TO THE SHIP", 0),
    S_CAR(CAR_TAXI, DWN(55, 65), 1, "NOW THE TAXI, DOWNTOWN", 0),
    S_HEAT(2, "THE CABBIE CALLED IT IN", "LOSE THEM"),
    S_DROP(F_LOSE, IND(55, 65), 0, "DRIVE IT TO THE SHIP", 0) };
static const Page n3p[] = {
    { "MARTA", "THE BUYER ISN'T PAYING. HE SAYS", "THE CARS NEVER CAME." },
    { "MARTA", "HIS SHIP SAILS IN AN HOUR WITH", "ALL THREE ON DECK." },
    { "NIKO", "THEN HE STILL HAS THE MONEY.", 0 } };
static const Step n3[] = {
    S_GO(F_CAR, IND(55, 65), 100, "GET TO THE SHIP", "BEFORE IT SAILS"),
    S_KILL(4, F_HERE, PED_GREY, IND(55, 62), 100, "CONVINCE THE CREW", 0),
    S_KILL(1, F_FLEE, PED_SUIT, IND(52, 60), 90, "THE BUYER IS RUNNING", 0),
    S_GO(F_FOOT, DYN, 0, "COLLECT WHAT HE OWES", 0),
    S_HEAT(2, "LOSE THE COPS", 0) };
static const Page n4p[] = {
    { "MARTA", "LAST PAYMENT. I'LL TAKE IT TO THE", "HOSPITAL MYSELF. IN A NICE CAR." },
    { "MARTA", "THE RED ONE THAT BUYER DROVE.", "IT'S PARKED ON THE CLIFFSIDE." },
    { "NIKO", "YOU PLANNED THIS FROM THE START.", 0 } };
static const Page n4a[] = {
    { "MARTA", "PAID. BOTH ARMS. ROMAN CRIED. HE", "SAYS HE DIDN'T." },
    { "MARTA", "THE BUYER'S WORKSHOP IS EMPTY NOW.", "I PUT YOUR NAME ON THE DOOR." } };
static const Step n4[] = {
    S_CAR(CAR_SUPER_RED, CLF(45, 60), 1, "STEAL THE BUYER'S RED CAR", "ON THE CLIFFSIDE"),
    S_HUNT(2, F_LOSE, CAR_MUSCLE_ORANGE, "HIS FRIENDS NOTICED", "LOSE THEM OR WRECK THEM"),
    S_DROP(F_LOSE, SHOPPOS, 0, "BRING IT TO MARTA", "AT ROMAN'S AUTO") };

/* =========================================================== SEASIDE: Gus and the boardwalk (Sal's log book) */
static const Page g1[] = {
    { "GUS", "BOWLING, POOL, FRIED DOUGH. FORTY", "YEARS I KEEP THIS BOARDWALK LIT." },
    { "GUS", "SOMEBODY CUTS MY POWER EVERY", "NIGHT. NO LIGHTS, NO CUSTOMERS." },
    { "NIKO", "YOU WANT ME TO FIX A FUSE?", 0 },
    { "GUS", "I WANT YOU TO FIX WHO PULLS IT.", 0 } };
static const Step o1[] = {
    S_SPOT(SEA(30, 40), "CHECK THE FIRST JUNCTION BOX", "CUT CLEAN THROUGH"),
    S_SPOT(SEA(45, 55), "CHECK THE SECOND ONE", "STILL WARM"),
    S_KILL(3, F_HERE, PED_NAVY, SEA(48, 57), 100, "THERE THEY ARE!", 0),
    S_GO(F_LOSE, SEA(35, 50), 0, "TELL GUS", 0) };
static const Page g2[] = {
    { "GUS", "CONTRACTORS. HIRED BY SOME CASINO", "COMPANY. THEY WANT US BANKRUPT." },
    { "GUS", "THEIR VANS ARE LINED UP BY THE", "BEACH LIKE THEY OWN IT." },
    { "NIKO", "NOT FOR LONG.", 0 } };
static const Step o2[] = {
    S_WRECK(3, CAR_VAN_WHITE, SEA(60, 45), 3, 0, "WRECK THE CONTRACTORS' VANS", 0),
    S_HEAT(2, "LOSE THE COPS", 0) };
static const Page g3[] = {
    { "GUS", "I KNEW SAL. HE DRANK HERE THE", "NIGHT BEFORE THE MARIE WENT DOWN." },
    { "GUS", "LEFT HIS LOG BOOK. I LENT IT TO A", "REPORTER. HE'S SELLING IT TO THEM!" },
    { "NIKO", "SAL'S LOG BOOK? WHERE IS HE?", 0 } };
static const Step o3[] = {
    S_TAIL(CAR_HATCH_WHITE, SEA(45, 60), 50, "FOLLOW THE REPORTER'S CAR", "SEE WHO'S BUYING"),
    S_KILL(4, F_HERE, PED_SUIT, DYN, 100, "THE BUYERS BROUGHT GUNS", 0),
    S_GO(F_FOOT, DYN, 0, "PICK UP SAL'S LOG BOOK", 0),
    S_GO(F_CAR | F_LOSE, SEA(35, 50), 0, "BRING IT BACK TO GUS", 0), S_SAY(9) };
static const Page g4[] = {
    { "GUS", "THE LIGHTS ARE BACK ON. TONIGHT I", "OPEN AGAIN. EVERYBODY'S COMING." },
    { "GUS", "SO ARE THEY. HOLD THE DOOR, NIKO.", "THE DOUGHNUTS ARE FREE." } };
static const Page g4a[] = {
    { "GUS", "FULL HOUSE! LOOK AT IT. YOU KNOW", "WHAT? I'M SEVENTY-ONE." },
    { "GUS", "TAKE THE BOWLING ALLEY. SAL WOULD", "HAVE LIKED A SOLDIER RUNNING IT." } };
static const Step o4[] = {
    S_DEFEND(4, PED_NAVY, SEA(35, 50), "KEEP THE BOARDWALK OPEN", "FOUR WAVES"),
    S_CHASE(0, CAR_SUV_WHITE, SEA(45, 50), 260, "THEIR BOSS IS LEAVING", "WRECK HIS CAR") };

/* =========================================================== GULL ISLAND: Buck and the links */
static const Page u1[] = {
    { "BUCK", "BUCK. I OWN THE BAR, THE BET AND", "THE BUNKERS. YOU GOLF?" },
    { "NIKO", "IN THE ARMY WE DUG HOLES. WE", "DIDN'T AIM AT THEM." },
    { "BUCK", "THEN DRIVE. MY MEMBERS ORDER", "DRINKS TO THEIR DOORS." } };
static const Step w1[] = { S_ROUNDS(5, F_CAR, 10, "DELIVER FOR THE CLUBHOUSE", "SLOW DOWN AT EACH STOP") };
static const Page u2[] = {
    { "BUCK", "A MEMBER LOST $9,000 TO ME AND", "FORGOT TO MENTION IT. DOWNTOWN." },
    { "BUCK", "DON'T HURT HIM. HE'S A TERRIBLE", "GOLFER. I NEED HIM." } };
static const Step w2[] = {
    S_CHASE(F_BAIL, CAR_SEDAN00, DWN(45, 55), 260, "CATCH THE MEMBER'S CAR", "RIDE HIS BUMPER"),
    S_GO(F_FOOT, DYN, 0, "THE CASH IS IN HIS GLOVE BOX", 0),
    S_GO(F_CAR | F_LOSE, GUL(45, 50), 0, "BRING IT TO BUCK", "ON GULL ISLAND") };
static const Page u3[] = {
    { "BUCK", "HALVORSEN WANTS MY FAIRWAYS FOR", "HER CASINO. SHE SENT SURVEYORS." },
    { "NIKO", "SURVEYORS WITH RIFLES?", 0 },
    { "BUCK", "SO YOU'VE MET THEM.", 0 } };
static const Step w3[] = {
    S_KILL(4, 0, PED_COP, GUL(40, 60), 110, "RUN OFF THE SURVEYORS", 0),
    S_WRECK(2, CAR_SUV_BLACK, GUL(55, 45), 2, 1, "AND THEIR TRUCKS", 0),
    S_HEAT(2, "LOSE THE COPS", 0) };
static const Page u4[] = {
    { "BUCK", "DOUBLE OR NOTHING. HER DRIVER SAYS", "NOBODY BEATS HIM ROUND THE ISLAND." },
    { "BUCK", "I SAID I KNEW A SOLDIER. I BET THE", "POOL HALL ON YOU." },
    { "NIKO", "YOU WHAT?", 0 } };
static const Page u4a[] = {
    { "BUCK", "HA! LOOK AT HIS FACE! THE POOL", "HALL'S STILL MINE. SO, IT'S YOURS." },
    { "NIKO", "WHAT DO I DO WITH A POOL HALL?", 0 },
    { "BUCK", "COUNT THE MONEY. LOSE ON PURPOSE.", 0 } };
static const Step w4[] = { S_ROUNDS(8, 0, 15, "EIGHT CHECKPOINTS", "BEAT HALVORSEN'S DRIVER") };

/* =========================================================== CLIFFSIDE: Vivian Cross, who was married to Pryce */
static const Page c1[] = {
    { "VIVIAN", "VIVIAN CROSS. I'M A LAWYER. MY", "EX-HUSBAND STOLE MY CAR." },
    { "NIKO", "CALL THE POLICE.", 0 },
    { "VIVIAN", "HE IS HOW YOU CALL THE POLICE.", "EDGAR PRYCE. AH. YOU KNOW HIM." },
    { "VIVIAN", "IT'S AT HIS OFFICE. BRING IT HOME", "WITHOUT A SCRATCH ON THE TAPES." } };
static const Step v1[] = {
    S_CAR(CAR_WAGON00, DWN(50, 35), 1, "TAKE BACK VIVIAN'S CAR", "FROM PRYCE'S OFFICE DOWNTOWN"),
    S_HEAT(2, "IT HAD AN ALARM", "LOSE THE COPS"),
    S_DROP(F_LOSE, CLF(50, 50), 0, "DRIVE IT HOME TO THE CLIFFSIDE", 0), S_SAY(10) };
static const Page c2[] = {
    { "VIVIAN", "THE TAPES NAME HIS BAGMAN. EVERY", "THURSDAY, THE SAME DRIVE." },
    { "VIVIAN", "FOLLOW HIM. I WANT THE ADDRESS,", "NOT THE BODY." } };
static const Step v2[] = {
    S_TAIL(CAR_LUXURY_BLACK, CLF(50, 60), 60, "FOLLOW THE BAGMAN", "STAY BACK"),
    S_SPOT(DYN, "GET OUT AND READ THE DOOR", "HALVORSEN SHIPPING, SUITE NINE"),
    S_GO(F_CAR | F_LOSE, CLF(50, 50), 0, "TELL VIVIAN", 0) };
static const Page c3[] = {
    { "VIVIAN", "SUITE NINE EMPTIES ITS SAFE", "TONIGHT. SOMEBODY WARNED THEM." },
    { "NIKO", "SO I STOP THE VAN.", 0 },
    { "VIVIAN", "I'M A LAWYER. I DIDN'T HEAR THAT.", "THE COAST ROAD, NIKO. HURRY." } };
static const Step v3[] = {
    S_CHASE(F_BAIL, CAR_VAN_WHITE, CLF(40, 45), 260, "STOP THE VAN", "RIDE ITS BUMPER"),
    S_KILL(3, F_HERE, PED_COP, DYN, 110, "BLACKLINE GUARDS", 0),
    S_KEEPCAR("TAKE THE VAN", 0),
    S_DROP(F_LOSE, CLF(50, 50), 0, "BRING IT TO VIVIAN", 0) };
static const Page c4[] = {
    { "VIVIAN", "EDGAR KNOWS IT'S ME. THERE ARE MEN", "IN MY GARDEN. IN MY ROSES." },
    { "NIKO", "LOCK THE DOOR. I'M CLOSE.", 0 } };
static const Page c4a[] = {
    { "VIVIAN", "THANK YOU. I KEPT HIS TAILOR IN", "THE DIVORCE. STAND STILL." },
    { "VIVIAN", "THERE. BLACK TIE. ONE DAY YOU'LL", "WEAR IT TO HIS TRIAL." } };
static const Step v4[] = {
    S_GO(F_CAR, CLF(50, 50), 90, "GET TO VIVIAN'S HOUSE", 0),
    S_DEFEND(3, PED_SUIT, CLF(50, 50), "PROTECT VIVIAN", "THREE WAVES"),
    S_CHASE(0, CAR_SUV_BLACK, CLF(45, 55), 260, "THE LAST ONES ARE RUNNING", "WRECK THEIR CAR") };

/* =========================================================== DOWNTOWN: Ruiz, who asks about the two officers */
static const Page r1[] = {
    { "RUIZ", "SERGEANT RUIZ. TWO OFFICERS DIED", "AT THE OLD MILL. MY FRIENDS." },
    { "NIKO", "I HEARD ABOUT IT.", 0 },
    { "RUIZ", "SHAW GAVE THE ORDER. I CAN'T PROVE", "IT. HIS OLD CREW STILL WORKS HERE." },
    { "RUIZ", "YOU WORKED FOR MORAN. HELP ME AND", "I DON'T ASK WHAT YOU DID." } };
static const Step z1[] = {
    S_TAIL(CAR_SEDAN_SILVER, DWN(40, 60), 50, "FOLLOW SHAW'S OLD PARTNER", "DON'T GET CLOSE"),
    S_SPOT(DYN, "SEE WHAT HE LEFT BEHIND", "A KEY TO AN EVIDENCE LOCKER"),
    S_GO(F_CAR | F_LOSE, DWN(35, 45), 0, "BRING RUIZ THE KEY", 0) };
static const Page r2[] = {
    { "RUIZ", "THE LOCKER WAS FULL OF CASH AND", "GUNS. THEY'RE MOVING THE REST." },
    { "RUIZ", "THREE CARS BY THE RIVER. IF THEY", "BURN, THE MONEY TRAIL STOPS." },
    { "NIKO", "YOU'RE ASKING ME, OFFICER?", 0 },
    { "RUIZ", "I'M LOOKING THE OTHER WAY.", "FOR TEN MINUTES." } };
static const Step z2[] = {
    S_WRECK(3, CAR_SEDAN_SILVER, DWN(70, 55), 4, 1, "BURN THE DIRTY COPS' CARS", 0),
    S_HEAT(3, "THEY CALLED IN THEIR FRIENDS", "LOSE THEM") };
static const Page r3[] = {
    { "RUIZ", "ONE OF THEM WILL TALK. HE'S SCARED", "AND HE'S WAITING FOR A RIDE." },
    { "RUIZ", "GET HIM TO THE HEIGHTS ALIVE.", 0 } };
static const Step z3[] = {
    S_PICKUP(PED_NAVY, DWN(65, 30), 0, "PICK UP THE WITNESS", 0),
    S_HUNT(2, 0, CAR_SEDAN_SILVER, "HIS OLD FRIENDS FOUND HIM", "WRECK THEM"),
    S_GO(F_CAR | F_LOSE, HTS(50, 50), 0, "TAKE HIM TO THE HEIGHTS", 0), S_SAY(11) };
static const Page r4[] = {
    { "RUIZ", "HE TALKED. SHAW GAVE THE ORDER.", "AND HE TOLD ME WHO PULLED THE" },
    { "RUIZ", "TRIGGER. IT WAS YOU, NIKO.", 0 },
    { "NIKO", "SHAW KNEW WHAT ROOM ROMAN WAS IN.", 0 },
    { "RUIZ", "THEY HAD KIDS. I'LL BE AT THE", "RIVER. COME AND FACE ME." } };
static const Page r4a[] = {
    { "", "TWO NAMES GO UP ON THE WALL AT THE", "STATION. SHAW'S NAME COMES DOWN." },
    { "NIKO", "I SEND THEIR FAMILIES MONEY NOW.", "IT DOESN'T HELP ME SLEEP." } };
static const Step z4[] = {
    S_CHOICE(4, PED_NAVY, DWN(75, 40), "SHOOT RUIZ, OR WALK UP TO RUIZ", "AND TELL THE TRUTH") };

/* =========================================================== THE HEIGHTS: Little Luis wants to race */
static const Page h1[] = {
    { "LUIS", "YOU PULLED ME OUT OF THAT VAN. NOW", "TEACH ME TO DRIVE LIKE THAT." },
    { "NIKO", "YOU'RE SEVENTEEN.", 0 },
    { "LUIS", "SO I'M LATE. SHOW ME THE HILL. SIX", "CHECKPOINTS. I'LL HOLD ON." } };
static const Step l1[] = { S_ROUNDS(6, 0, 13, "SHOW LUIS THE HILL", "SIX CHECKPOINTS") };
static const Page h2[] = {
    { "LUIS", "I FOUND MY CAR. A GREEN WIDEBODY.", "SOMEBODY ELSE IS DRIVING IT." },
    { "NIKO", "THEN IT ISN'T YOUR CAR.", 0 },
    { "LUIS", "THEY TOOK IT FROM MY BROTHER.", "BEFORE HIS FUNERAL." } };
static const Step l2[] = {
    S_CHASE(F_BAIL, CAR_TUNER_GREEN, HTS(55, 55), 260, "CATCH THE GREEN WIDEBODY", "DON'T WRECK IT"),
    S_KEEPCAR("GET IN", 0),
    S_DROP(F_LOSE, HTS(40, 45), 0, "BRING IT TO LUIS", 0) };
static const Page h3[] = {
    { "KANE", "THE KID ENTERED THE HILL RACE. THE", "CREW THAT SHOT HIS BROTHER RUNS IT." },
    { "KANE", "DRIVE FOR HIM. HE'S GOOD, BUT HE", "WON'T WALK AWAY IF HE LOSES." } };
static const Page h3a[] = {
    { "LUIS", "YOU WON. THEY PAID. NOBODY GOT", "SHOT. IS THAT ALLOWED?" },
    { "KANE", "WEAR THE GREEN, NIKO. YOU'RE ONE", "OF US. DON'T LET IT GO TO WASTE." } };
static const Step l3[] = {
    S_ROUNDS(9, 0, 16, "WIN THE HILL RACE", "NINE CHECKPOINTS"),
    S_HUNT(2, 0, CAR_MUSCLE_ORANGE, "SORE LOSERS", "WRECK THEM") };

/* mid-mission talk (S_SAY 5 and up) */
static const Page say5[] = {
    { "", "THE COUNTING ROOM. A WALL OF NAMES", "AND NUMBERS. ROMAN'S IS AT THE TOP." },
    { "NIKO", "HALF THE WATERFRONT IS ON THAT", "WALL. NOBODY EVER GETS TO ZERO." } };
static const Page say6[] = {
    { "MARTA", "A PRINTING PRESS. IN BAY TWO.", "OVER THE LEAK." },
    { "DEE", "FREEDOM OF THE PRESS IS DAMP.", "WE PRINT TONIGHT." } };
static const Page say7[] = {
    { "VIVIAN", "THE CASE IS FILED. BUT THE COURT", "WANTS THE ORIGINALS, NOT COPIES." },
    { "VIVIAN", "HALVORSEN WOULD KEEP THOSE CLOSE.", "FIND ME THE REAL DEEDS." } };
static const Page say8[] = {
    { "DEE", "YOU ACTUALLY LIVE HERE?", 0 },
    { "NIKO", "I SLEEP HERE. LIVING COMES AFTER.", 0 } };
static const Page say9[] = {
    { "GUS", "LAST PAGE. 'BOARDED BY MORAN'S MEN.", "PRYCE'S MAN BAXTER WITH THEM.'" },
    { "NIKO", "SAL WROTE IT DOWN. GOOD OLD SAL.", 0 } };
static const Page say10[] = {
    { "VIVIAN", "HE TALKS IN HIS SLEEP. I RECORDED", "NINE YEARS OF IT. HERE, LISTEN." } };
static const Page say11[] = {
    { "", "HE DOESN'T LOOK AT YOU THE WHOLE", "WAY. THEN HE DOES." },
    { "", "HE KNOWS YOUR FACE.", 0 } };
static const struct { const Page *pg; u8 n; } story_says[] = {
    { say0, NPAGES(say0) }, { say1, NPAGES(say1) }, { say2, NPAGES(say2) }, { say3, NPAGES(say3) }, { say4, NPAGES(say4) },
    { say5, NPAGES(say5) }, { say6, NPAGES(say6) }, { say7, NPAGES(say7) }, { say8, NPAGES(say8) }, { say9, NPAGES(say9) },
    { say10, NPAGES(say10) }, { say11, NPAGES(say11) } };

/* the paid work any corner store or workshop has, again and again */
static const Step j_race[] = { S_ROUNDS(8, 0, 15, "STREET RACE", "EIGHT CHECKPOINTS") };
static const Step j_run[] = { S_ROUNDS(5, F_CAR, 9, "DELIVERY RUN", "SLOW DOWN AT EACH STOP") };

/* jobs NACT1 + 31 and up, after the forty of the acts (story_acts.h) */
#define SIDE_DEFS \
    MDEF_COST("FRIDAY", PED_SUIT, OLD(40, 55), q_friday, s_friday, 300, 2500), \
    MDEF_COST("HOT PRESS", PED_DEE, IND(25, 50), q_press, s_press, 1500, 25000), \
    MDEF_COST("RETAINER", PED_WOMAN_A, DWN(45, 45), q_lawyer, s_lawyer, 2500, 40000), \
    MDEF_COST("NEW KEYS", PED_MARTA, OLD(35, 45), q_keys, s_keys, 3500, COST_HOME), \
    MDEF_COST("WAR CHEST", PED_SUIT, IND(65, 45), q_chest, s_chest, 4000, 45000), \
    MDEF("DAILY BREAD", PED_WOMAN_B, BRK(45, 48), b1, k1, 700), \
    MDEF("INSURANCE", PED_WOMAN_B, BRK(45, 48), b2, k2, 1000), \
    MDEF("BREAD IN THE OVEN", PED_WOMAN_B, BRK(50, 45), b3, k3, 1500), \
    MDEF_AFTER("THE LANDLORD", PED_WOMAN_B, BRK(45, 48), b4, k4, 2000, b4a), \
    MDEF("THE LIST", PED_MARTA, IND(45, 55), i1, n1, 900), \
    MDEF("DON'T ASK", PED_MARTA, IND(45, 55), n2p, n2, 1600), \
    MDEF("PAST DUE", PED_MARTA, IND(45, 55), n3p, n3, 2200), \
    MDEF_AFTER("BOTH ARMS", PED_MARTA, IND(45, 55), n4p, n4, 1500, n4a), \
    MDEF("LIGHTS OUT", PED_WHITE, SEA(38, 48), g1, o1, 1000), \
    MDEF("BEACH PARKING", PED_WHITE, SEA(38, 48), g2, o2, 1500), \
    MDEF("SAL'S LOG BOOK", PED_WHITE, SEA(38, 48), g3, o3, 2000), \
    MDEF_AFTER("OPENING NIGHT", PED_WHITE, SEA(38, 48), g4, o4, 2500, g4a), \
    MDEF("NINETEENTH HOLE", PED_GREY, GUL(48, 48), u1, w1, 900), \
    MDEF("BAD LOSER", PED_GREY, GUL(48, 48), u2, w2, 1800), \
    MDEF("OUT OF BOUNDS", PED_GREY, GUL(48, 48), u3, w3, 2200), \
    MDEF_AFTER("DOUBLE OR NOTHING", PED_GREY, GUL(48, 48), u4, w4, 2500, u4a), \
    MDEF("CUSTODY", PED_WOMAN_A, CLF(52, 48), c1, v1, 1500), \
    MDEF("THURSDAYS", PED_WOMAN_A, CLF(52, 48), c2, v2, 1800), \
    MDEF("SUITE NINE", PED_WOMAN_A, CLF(52, 48), c3, v3, 2500), \
    MDEF_AFTER("ROSES", PED_WOMAN_A, CLF(40, 40), c4, v4, 3000, c4a), \
    MDEF("OLD MILL", PED_NAVY, DWN(38, 48), r1, z1, 1500), \
    MDEF("TEN MINUTES", PED_NAVY, DWN(38, 48), r2, z2, 2500), \
    MDEF("THE WITNESS", PED_NAVY, DWN(38, 48), r3, z3, 2500), \
    MDEF_AFTER("THE RIVER", PED_NAVY, DWN(38, 48), r4, z4, 1000, r4a), \
    MDEF("LITTLE LUIS", PED_GREEN, HTS(42, 48), h1, l1, 1200), \
    MDEF("WIDEBODY", PED_GREEN, HTS(42, 48), h2, l2, 2000), \
    MDEF_AFTER("THE HILL RACE", PED_SUIT, HTS(42, 48), h3, l3, 4000, h3a), \
    { "STREET RACE", 0, 0, 0, 0, 0, NSTEPS(j_race), j_race, 1500, 0, 0, 0 }, \
    { "DELIVERY RUN", 0, 0, 0, 0, 0, NSTEPS(j_run), j_run, 450, 0, 0, 0 }

enum { M_FRIDAY = NMISSIONS, M_PRESS, M_RETAINER, M_KEYS, M_CHEST, M_BROOK, M_LIST = M_BROOK + 4, M_BOARD = M_LIST + 4, M_GOLF = M_BOARD + 4,
       M_CROSS = M_GOLF + 4, M_RUIZ = M_CROSS + 4, M_LUIS = M_RUIZ + 4, M_RACE = M_LUIS + 3, M_RUN, NJOBS };
/* the main story, in the order it is told */
static const u8 main_order[] = { 0, 1, 2, M_FRIDAY, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, M_PRESS, 20, 21, 22, 23, 24, 25,
    M_RETAINER, 26, 27, M_KEYS, 28, 29, M_CHEST, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39 };
#define NMAIN ((int)sizeof main_order)
/* the side stories: jobs first..first + n - 1 in turn, once 'unlock' main jobs are done. The last one leaves you
   something: a business of type gift in that district, or (gift >= 32) outfit gift - 32 */
typedef struct { u8 first, n, unlock, dist, gift; const char *who, *where; } Chain;
static const Chain chains[NCHAINS] = {
    { 0, NMAIN, 0, NM_D_OLDTOWN, 0, 0, 0 },
    { M_BROOK, 4, 2, NM_D_BROOKSIDE, SHOP_STORE, "HALYNA NEEDS A DRIVER", "GREEN MARKER IN BROOKSIDE" },
    { M_LIST, 4, 3, NM_D_INDUSTRIAL, SHOP_MOD, "MARTA HAS A LIST OF CARS", "GREEN MARKER IN THE PORT" },
    { M_BOARD, 4, 5, NM_D_SEASIDE, SHOP_BOWL, "GUS NEEDS HELP AT THE BEACH", "GREEN MARKER IN SEASIDE" },
    { M_GOLF, 4, 8, NM_D_GULL, SHOP_POOL, "BUCK IS HIRING", "GREEN MARKER ON GULL ISLAND" },
    { M_CROSS, 4, 11, NM_D_CLIFFSIDE, 32 + 7, "A LAWYER ASKED FOR YOU", "GREEN MARKER ON THE CLIFFSIDE" },
    { M_RUIZ, 4, 13, NM_D_DOWNTOWN, 32 + 6, "A COP IS ASKING ABOUT YOU", "GREEN MARKER DOWNTOWN" },
    { M_LUIS, 3, 17, NM_D_HEIGHTS, 32 + 3, "LUIS WANTS A WORD", "GREEN MARKER IN THE HEIGHTS" } };
