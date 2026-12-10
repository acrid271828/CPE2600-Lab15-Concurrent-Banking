#define MAX_TOKENS 2


/**
 * Stops all threads and saves account data
 */
void exit_handler(int sig);

/**
 * Initialises the UDP hosting for the server
 */
int server_init();

/**
 * Loads account data
 */
int database_init();

/**
 * Splits a user's input by spaces
 */
int tokenize(char* (*tokens)[MAX_TOKENS], char* line);

/**
 * Saves all accounts to the database
 */
int save_accounts();


/**
 * Timestamps a message and sends it to the log
 */
void logprint(char* message);