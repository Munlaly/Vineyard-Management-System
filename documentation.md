# Mountain Judge Vineyard Management System

## 1. Project Description
This project is a C-based backend application developed for the "Operating System Highlands" mountain judge. Its purpose is to accurately track and manage vineyard infection levels and production data to prevent the spread of golden yellowing. The system reads structured text files containing vineyard records (location, production site, plot, grape variety, area, vineyard type, and damage percentage) and loads them into a dynamically resizing array (Vector) in memory. 

Beyond data entry, the application features a multi-processing **Spring Inspection Campaign** module that utilizes POSIX `fork`, `pipe`, and `signal` system calls to simulate hierarchical administrative tasks between a Parent (Inspector) and Children (Officers). It uses POSIX-standard system calls (`open`, `read`, `write`, `close`) for file I/O, ensuring compatibility with standard Linux operating system environments. 

The application architecture follows the Model-View-Controller (MVC) pattern, utilizing an interactive infinite-loop terminal menu to separate data manipulation from terminal output and user inputs.

## 2. Core Features
* **Complete CRUD Functionality:** Users can reliably Create, Read, Update, and Delete vineyard records dynamically during runtime.
* **Multi-Processing Architecture:** Utilizes POSIX `fork()` to spawn concurrent child processes to handle localized vineyard operations.
* **Inter-Process Communication (IPC):** Implements unidirectional POSIX pipes to securely stream raw binary struct data (`Record`) directly from the parent to child processes, bypassing the need for string serialization.
* **Asynchronous Synchronization:** Uses POSIX `signal` (`SIGUSR1`, `SIGUSR2`) and polling (`usleep`) to safely orchestrate execution states between the parent and children without deadlocking.
* **Transaction-Safe Updates:** Record modifications are performed on a temporary copy in memory. The main database is only overwritten if all user inputs are fully validated, completely preventing partial data corruption.
* **Interactive Command-Line Interface:** A persistent menu driven by an infinite `while` loop and `switch` statement that routes user commands to specific application features, with built-in options to safely cancel operations at any prompt.
* **Safe User Input Handling:** Protects against infinite loops and invalid data by manually flushing the `stdin` buffer character-by-character, avoiding the Undefined Behavior of `fflush(stdin)`. Strings are read securely using `fgets`.
* **Amortized Dynamic Memory:** Implements a custom "Vector" data structure that automatically grows using Python's highly optimized list-growth algorithm when capacity is reached, and safely shifts elements to prevent memory fragmentation upon deletion.
* **Dirty Flag Optimization:** Tracks unsaved changes in RAM using a custom flag, preventing expensive and unnecessary disk write operations if the user exits without modifying data.

## 3. Data Structures

### `AppMode` (Enum)
A state machine enumerator used by the main Controller loop to route user menu selections.
* `MODE_LIST_ALL = 1`: Prints every record currently in memory.
* `MODE_LIST_LOC`: Filters and prints records by a specific location.
* `MODE_LIST_GRAPE`: Filters and prints records by a specific grape type.
* `MODE_ADD`: Prompts the user for record details and appends to the vector.
* `MODE_UPDATE`: Prompts for an ID and allows selective modification of specific fields.
* `MODE_DELETE`: Prompts for an ID and removes the record from the vector.
* `MODE_EXIT`: Triggers the `save_data` routine, frees heap memory, and closes the application gracefully.
* `MODE_INSPECT`: Initiates the multi-processing Spring Inspection Campaign, splitting data into pipes based on infection thresholds and auto-deleting destroyed plots.

### `Record`
Represents a single row of data for a specific vineyard plot. Ordered by type size to ensure optimal memory alignment.
* `int area`: Size of the plot in square fathoms.
* `int dmg_perc`: Percentage of damage/infection.
* `unsigned int id`: A unique, auto-incrementing primary key generated at runtime.
* `char location[50]`: General location (e.g., Somló).
* `char prod_site[50]`: Specific production site.
* `char plot[50]`: Plot identifier.
* `char grape_type[50]`: Variety of grape.
* `char vineyard_type[50]`: Type of vineyard (e.g., Traditional, Terraced).

### `RecordVector`
A dynamic array container used to manage a collection of `Record` structs in contiguous heap memory.
* `Record *records`: Pointer to the dynamically allocated array of records.
* `unsigned current_size`: The number of records currently stored.
* `unsigned int max_size`: The maximum capacity currently allocated in memory.
* `char has_changed`: Boolean flag (0 = False, 1 = True) tracking if the data has been modified since the last disk save.
* `char is_sorted_by_id`: Boolean flag (0 = False, 1 = True) indicating if the array is sorted. 

## 4. API Documentation: Vector Management
* **`create_record_vector(const unsigned int size)`**
  * **Description:** Allocates heap memory for a new `RecordVector` and initializes state flags.
  * **Returns:** A `RecordVector` struct. Check `vector.records == NULL` for allocation failure.
* **`free_record_vector(RecordVector *vector)`**
  * **Description:** Safely releases the heap memory utilized by the vector's array.
  * **Returns:** `void`.
* **`resize_record_vector(RecordVector *vector)`**
  * **Description:** Expands capacity using `realloc` and an amortized growth formula.
  * **Returns:** `0` on success, `-1` on memory reallocation failure.
* **`add_record(RecordVector *vector, Record *record)`**
  * **Description:** Appends a deep copy of a `Record` to the end of the vector, auto-resizing if necessary, and flags the database as modified.
  * **Returns:** `0` on success, `-1` if memory resizing fails.
* **`remove_record(RecordVector *vector, int idx)`**
  * **Description:** Safely removes a record by shifting all subsequent array elements one position left and flags the database as modified.
  * **Returns:** `0` on success, `-1` if the provided index is out of bounds.

## 5. API Documentation: File I/O & Serialization
* **`read_line(int fd, char *buffer, int max_length)`**
  * **Description:** Reads a file byte-by-byte using the POSIX `read()` system call until it encounters a newline (`\n`) or EOF. Safely ignores `\r` for cross-platform compatibility.
  * **Returns:** `>0` (number of bytes read) on success, `0` on EOF, `-1` on file read error.
* **`parse_line(char *line, Record *record)`**
  * **Description:** Uses `strtok` to slice a pipe-delimited string into tokens and maps them to a `Record` struct.
  * **Returns:** `0` on success, `-1` if the string formatting is invalid.
* **`load_file(RecordVector *vector, const char *filename)`**
  * **Description:** Orchestrates reading the initial data from the disk into the memory vector.
  * **Returns:** 
    * `0`: Success.
    * `-1`: File I/O error (file not found, read error, or formatting issue).
    * `-2`: Memory allocation error when creating the vector.
* **`write_record_to_file(int fd, const Record *record)`**
  * **Description:** Serializes a `Record` into a pipe-delimited text string and writes it to the file descriptor.
  * **Returns:** `>0` (number of bytes written), or `-1` if string formatting (`snprintf`) fails.
* **`save_data(const RecordVector *vector, const char *filename)`**
  * **Description:** Checks the dirty flag. If changes exist, opens the file with `O_TRUNC` to wipe old data and iterates through the vector to write all records.
  * **Returns:** `0` on success (or if skipped because no changes exist), `-1` if opening or writing to the file fails.

## 6. API Documentation: Interactive Modes & Display
* **`read_string_input(const char *prompt, char *buffer, int max_len)`**
  * **Description:** A safe wrapper for `fgets` that correctly trims newline characters, flushes overflow buffers, and rejects empty inputs.
  * **Returns:** `0` on success, `-1` on empty input or read error.
* **`select_record(RecordVector *vector, int id)`**
  * **Description:** Uses C's built-in `bsearch` to quickly locate a record by its ID. Sorts the vector first if needed.
  * **Returns:** A pointer (`Record *`) to the found record, or `NULL` if the ID does not exist.
* **`handle_add_mode(RecordVector *vector)`**
  * **Description:** Prompts the user for 7 specific data points. Reverts the ID counter if addition fails.
* **`handle_delete_mode(RecordVector *vector, int id)`**
  * **Description:** Locates a specific record by ID and removes it from the vector.
* **`handle_update(RecordVector *vector, int id)`**
  * **Description:** Provides a sub-menu to modify specific fields. Uses a temporary copy to prevent partial updates.
* **`handle_list_grape(RecordVector *vector)` / `handle_list_location(RecordVector *vector)`**
  * **Description:** Performs an $O(n)$ linear search, printing all records with a matching field using case-insensitive `strcasecmp`.
* **`print_record(const Record *record)` / `print_to_console(const RecordVector *vector)`**
  * **Description:** Display functions for rendering records cleanly in the terminal.

## 7. API Documentation: Inter-Process Communication (IPC)
* **`signal_handler(int sig_num)`**
  * **Description:** Catches asynchronous signals (`SIGUSR1` for readiness, `SIGUSR2` for completion) from child processes and safely increments `volatile sig_atomic_t` global counters to synchronize execution.
* **`run_destruction_officer(int read_fd, pid_t parent_pid)`**
  * **Description:** Child process logic. Sends a readiness signal to the parent, then traps itself in a `read()` loop pulling raw `Record` structs from the pipe. Outputs the destruction mandate until the pipe is closed by the parent, then signals completion and safely exits.
* **`run_control_officer(int read_fd, pid_t parent_pid)`**
  * **Description:** Child process logic. Mirrors the Destruction Officer workflow but outputs the chemical control mandate for healthy plots.
* **`handle_inspect_mode(RecordVector *vector)`**
  * **Description:** The Parent (Inspector) process control block. Resets signal counters, binds the signal handler, establishes two memory pipes, and spawns the two child officers using `fork()`. It efficiently waits (`usleep`) for children to report ready, sequentially distributes the data via the pipes based on the 30% damage threshold, directly deletes destroyed records from the parent vector, sends EOF signals by closing the pipe write ends, and reaps the child processes via `wait()` before printing a final summary report.