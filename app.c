#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>     // for open(), O_RDONLY, O_WRONLY
#include <unistd.h>    // for read(), write(), close()
#include <strings.h>   // for strcasecmp()
#include <sys/types.h> // pid_t
#include <sys/wait.h>  // wait(), waitpid()
#include <signal.h>    // signal(), kill()
#include <time.h>    // usleep()

#define MAX_STR_LEN 50
#define NUMBER_OF_FIELDS 7
#define FILE_HEADER "Location | Production_Site | Plot | Grape_Type | Vineyard_Type | Area_Fathoms | Damage_Percentage\n"
#define TARGET_DAMAGE_PERCENTAGE 30

typedef enum
{
    MODE_LIST_ALL = 1, // Print every record
    MODE_LIST_LOC,     // Ask for a string, print matches
    MODE_LIST_GRAPE,   // Ask for a string, print matches
    MODE_ADD,          // Ask for 7 fields, append to vector
    MODE_UPDATE,       // Ask for an ID, modify that specific struct
    MODE_DELETE,       // Ask for an ID, remove from vector
    MODE_EXIT,         // Trigger save_data and close program
    MODE_INSPECT       // Start the inspection
} AppMode;

typedef struct
{
    int area;
    int dmg_perc;
    unsigned int id;

    char location[MAX_STR_LEN];
    char prod_site[MAX_STR_LEN];
    char plot[MAX_STR_LEN];
    char grape_type[MAX_STR_LEN];
    char vineyard_type[MAX_STR_LEN];
} Record;

typedef struct
{
    Record *records;
    unsigned current_size;
    unsigned int max_size;
    char is_sorted_by_id; // 0 -> False, 1 -> True used to select a record with bsearch
    char has_changed;     // 0 -> False, 1 -> True the data has been changed
} RecordVector;

// Global helpers
void clear_input_buffer();
int read_string_input(const char *prompt, char *buffer, int max_len);
int record_cmp(const void *p, const void *q);

// Managing vector
RecordVector create_record_vector(const unsigned int size);
void free_record_vector(RecordVector *vector);
int add_record(RecordVector *vector, Record *record);
int resize_record_vector(RecordVector *vector);
int remove_record(RecordVector *vector, int idx);
Record *select_record(RecordVector *vector, int id);

// Reading records
int read_line(int fd, char *buffer, int buffer_size);
int parse_line(char *line, Record *record);
int load_file(RecordVector *vector, const char *filename);

// Printing and saving records
void print_record(const Record *record);
void print_to_console(const RecordVector *vector);
int write_record_to_file(int fd, const Record *record);
int save_data(const RecordVector *vector, const char *filename);

// IPC
void signal_handler(int sig_num);

// Officers
void run_destruction_officer(int read_fd, pid_t parent_pid);
void run_control_officer(int read_fd, pid_t parent_pid);

// Handling modes
void handle_add_mode(RecordVector *vector);
void handle_delete_mode(RecordVector *vector, int id);
void handle_update(RecordVector *vector, int id);
void handle_list_grape(RecordVector *vector);
void handle_list_location(RecordVector *vector);
void handle_inspect_mode(RecordVector *vector);

// Global variables
int current_id = 0;
volatile sig_atomic_t officers_ready_count = 0;
volatile sig_atomic_t officers_done_count = 0;

int main(int argc, char **argv)
{
    printf("Hajra Fradi!!!\n");

    char data_file_name[MAX_STR_LEN];

    if (argc > 1)
    {
        strncpy(data_file_name, argv[1], MAX_STR_LEN - 1);
        data_file_name[MAX_STR_LEN - 1] = '\0';
    }
    else
    {
        printf("Enter the input file name: ");
        scanf("%49s", data_file_name);
    }

    RecordVector records;

    // Try reading the records from the file
    int load_file_try = load_file(&records, data_file_name);
    if (load_file_try != 0)
    {
        if (load_file_try == -1)
            printf("Exiting program due to file load error.\n");
        else
            printf("Exiting program due to memory error.\n");
        return 1;
    }
    else
    {
        printf("Data loaded from file!\n");
    }

    while (1)
    {
        int mode;
        printf("\n==========================================\n");
        printf("Choose a mode!\n");
        printf("1) List All\n");
        printf("2) List By Location\n");
        printf("3) List By Grape Type\n");
        printf("4) Add new Record\n");
        printf("5) Update Record\n");
        printf("6) Delete Record\n");
        printf("7) Exit\n");
        printf("8) Inspect\n");
        printf("==========================================\n");

        printf("Enter the number for the mode: ");
        if (scanf("%d", &mode) != 1)
        {
            mode = 0; // set the mode to invalid if an invalid character was typed
        }

        clear_input_buffer();

        switch (mode)
        {
        case MODE_LIST_ALL:
        {
            print_to_console(&records);
            break;
        }
        case MODE_EXIT:
        {
            int try_save_data = save_data(&records, data_file_name);
            if (try_save_data == 0)
            {
                free_record_vector(&records);
                return 0;
            }
            else
            {
                printf("Changes could not be saved!\n");
                break;
            }
        }
        case MODE_ADD:
        {
            printf("\n--- Add Mode ---\n");
            printf("Press 'C' to exit or any other key to continue: ");
            int key = getchar(); // Safely use int for getchar

            if (key != '\n')
            {
                clear_input_buffer();
            }

            if (key == 'C' || key == 'c')
            {
                printf("Add mode canceled.\n");
                break;
            }
            handle_add_mode(&records);
            break;
        }

        case MODE_DELETE:
        {
            printf("\n--- Delete Mode ---\n");
            printf("Press 'C' to exit or any other key to continue: ");
            int key = getchar();

            if (key != '\n')
            {
                clear_input_buffer();
            }

            if (key == 'C' || key == 'c')
            {
                printf("Delete mode canceled.\n");
                break;
            }

            printf("Enter the ID to be removed: ");
            int id;
            if (scanf("%d", &id) != 1)
                id = -1;

            clear_input_buffer();

            if (id != -1)
            {
                handle_delete_mode(&records, id);
            }
            else
            {
                printf("Invalid ID entered.\n");
            }
            break;
        }
        case MODE_UPDATE:
        {

            printf("\n--- Update Mode ---\n");
            printf("Press 'C' to exit or any other key to continue: ");
            int key = getchar();

            if (key != '\n')
            {
                clear_input_buffer();
            }

            if (key == 'C' || key == 'c')
            {
                printf("Update mode canceled.\n");
                break;
            }

            printf("Enter the ID to be updated: ");
            int id;
            if (scanf("%d", &id) != 1)
                id = -1;

            clear_input_buffer();

            if (id != -1)
            {
                handle_update(&records, id);
            }
            else
            {
                printf("Invalid ID entered.\n");
            }
            break;
        }
        case MODE_LIST_GRAPE:
        {
            printf("\n--- List By Grape Mode ---\n");
            printf("Press 'C' to exit or any other key to continue: ");
            int key = getchar();

            if (key != '\n')
            {
                clear_input_buffer();
            }

            if (key == 'C' || key == 'c')
            {
                printf(" List By Grape mode canceled.\n");
                break;
            }
            handle_list_grape(&records);
            break;
        }
        case MODE_LIST_LOC:
        {
            printf("\n--- List By Location Mode ---\n");
            printf("Press 'C' to exit or any other key to continue: ");
            int key = getchar();

            if (key != '\n')
            {
                clear_input_buffer();
            }

            if (key == 'C' || key == 'c')
            {
                printf(" List By Location mode canceled.\n");
                break;
            }
            handle_list_location(&records);
            break;
        }
        case MODE_INSPECT:
        {
            printf("\n---Inspect Mode ---\n");
            printf("Press 'C' to exit or any other key to continue: ");
            int key = getchar();

            if (key != '\n')
            {
                clear_input_buffer();
            }

            if (key == 'C' || key == 'c')
            {
                printf("Inspect mode cancelled.\n");
                break;
            }

            handle_inspect_mode(&records);
            break;
        }
        default:
        {
            printf("Invalid option! Please enter a valid number.\n");
        }
        }
    }
    return 0;
}

// Global helpers
void clear_input_buffer(void)
{
    int c;
    while ((c = getchar()) != '\n' && c != EOF)
        ;
}

// Handle vector
RecordVector create_record_vector(const unsigned int size)
{
    RecordVector vector;
    vector.records = (Record *)malloc(sizeof(Record) * size);
    if (vector.records == NULL)
    {
        perror("memory allocation for records failed!\n");
        return vector;
    }

    vector.max_size = size;
    vector.current_size = 0;
    vector.is_sorted_by_id = 1;
    vector.has_changed = 0;

    return vector;
}

void free_record_vector(RecordVector *vector)
{
    free(vector->records);
    return;
}

int add_record(RecordVector *vector, Record *record)
{
    // if the vetor is full resize it
    if (vector->current_size >= vector->max_size)
    {
        if (resize_record_vector(vector) != 0)
        {
            return -1;
        }
    }

    // if resizeing succeeds or is not needed add new record
    Record *target_slot = &vector->records[vector->current_size];
    *target_slot = *record;

    vector->current_size++;
    vector->has_changed = 1;

    return 0;
}

int resize_record_vector(RecordVector *vector)
{
    // pythonic formula for new size
    unsigned int new_size = vector->current_size + (vector->current_size >> 3) +
                            ((vector->current_size < 9) ? 3 : 6);
    Record *new_vector = (Record *)realloc(vector->records, new_size * sizeof(Record));

    if (new_vector == NULL)
    {
        fprintf(stderr, "Resizing failed\n");
        return -1;
    }

    vector->records = new_vector;
    vector->max_size = new_size;
    return 0;
}

int remove_record(RecordVector *vector, int idx)
{
    if (idx < 0 || (unsigned int)idx >= vector->current_size)
    {
        fprintf(stderr, "Index out of range when deleting from vector!\n");
        return -1;
    }
    for (unsigned int i = (unsigned int)idx; i < vector->current_size - 1; ++i)
    {
        vector->records[i] = vector->records[i + 1];
    }
    vector->current_size--;
    vector->has_changed = 1;
    return 0;
}

// Handle reading record
int read_line(int fd, char *buffer, int max_length)
{
    int i = 0;
    char c;
    ssize_t bytes_read;

    // leave 1 place for null terminator
    while (i < max_length - 1)
    {
        bytes_read = read(fd, &c, 1);

        if (bytes_read < 0)
            return -1; // error reading from file
        if (bytes_read == 0)
            break; // EOF reached
        if (c == '\n')
            break; // end of line reached

        // ignore carriage return to make the text file platform independent
        if (c != '\r')
        {
            buffer[i] = c;
            ++i;
        }
    }

    // null terminate the buffer
    buffer[i] = '\0';

    return i; // buffer length
}

int parse_line(char *line, Record *record)
{
    // get Location
    char *token = strtok(line, "|");
    if (token == NULL)
        return -1; // eof or format issue
    strncpy(record->location, token, MAX_STR_LEN - 1);
    record->location[MAX_STR_LEN - 1] = '\0';

    // get Production Site
    token = strtok(NULL, "|");
    if (token == NULL)
    {
        fprintf(stderr, "Data formating issue encountered when reading from line %d!\n", record->id);
        return -1;
    }
    strncpy(record->prod_site, token, MAX_STR_LEN - 1);
    record->prod_site[MAX_STR_LEN - 1] = '\0';

    // get Plot
    token = strtok(NULL, "|");
    if (token == NULL)
    {
        fprintf(stderr, "Data formating issue encountered when reading from line %d!\n", record->id);
        return -1;
    }
    strncpy(record->plot, token, MAX_STR_LEN - 1);
    record->plot[MAX_STR_LEN - 1] = '\0';

    // get Grape Type
    token = strtok(NULL, "|");
    if (token == NULL)
    {
        fprintf(stderr, "Data formating issue encountered when reading from line %d!\n", record->id);
        return -1;
    }
    strncpy(record->grape_type, token, MAX_STR_LEN - 1);
    record->grape_type[MAX_STR_LEN - 1] = '\0';

    // get Vineyard Type
    token = strtok(NULL, "|");
    if (token == NULL)
    {
        fprintf(stderr, "Data formating issue encountered when reading from line %d!\n", record->id);
        return -1;
    }
    strncpy(record->vineyard_type, token, MAX_STR_LEN - 1);
    record->vineyard_type[MAX_STR_LEN - 1] = '\0';

    // get Area
    token = strtok(NULL, "|");
    if (token == NULL)
    {
        fprintf(stderr, "Data formating issue encountered when reading from line %d!\n", record->id);
        return -1;
    }
    record->area = atoi(token);

    // get Damage Percentage
    token = strtok(NULL, "|");
    if (token == NULL)
    {
        fprintf(stderr, "Data formating issue encountered when reading from line %d!\n", record->id);
        return -1;
    }
    record->dmg_perc = atoi(token);

    return 0;
}

int load_file(RecordVector *vector, const char *filename)
{
    int f = open(filename, O_RDONLY);

    if (f < 0)
    {
        fprintf(stderr, "Input file '%s' not found\n", filename);
        return -1;
    }

    // create a buffer that can hold the bytes from a line
    char line_buffer[NUMBER_OF_FIELDS * MAX_STR_LEN];

    if (read_line(f, line_buffer, sizeof(line_buffer)) <= 0)
    {
        fprintf(stderr, "Could not read the number of records!\n");
        close(f);
        return -1;
    }

    int num_records = atoi(line_buffer);
    int num_parsed_records = 0;

    // try to create vector
    *vector = create_record_vector(num_records);
    if (vector->records == NULL)
    {
        close(f);
        return -2;
    }

    // read file header
    if (read_line(f, line_buffer, sizeof(line_buffer)) <= 0)
    {
        fprintf(stderr, "Could not read the file header!\n");
        close(f);
        return -1;
    }

    // read data and append to vector
    for (int i = 0; i < num_records; ++i)
    {
        Record current_record;
        current_record.id = ++current_id;                                 // increase id manually
        int read_status = read_line(f, line_buffer, sizeof(line_buffer)); // stores what happened during read

        if (read_status == -1)
        {
            fprintf(stderr, "Could not read line %d from file '%s'\n", current_id, filename);
            close(f);
            return -1;
        }

        // stop reading & parsing if EOF reached
        if (read_status == 0)
        {
            break;
        }

        // try to parse the line
        if (parse_line(line_buffer, &current_record) == 0)
        {
            add_record(vector, &current_record);
            ++num_parsed_records;
        }
    }

    // the vector is sorted by id after it is read from the file
    vector->is_sorted_by_id = 1;
    vector->has_changed = 0;

    printf("%d Records read successfully from file %s\n", num_parsed_records, filename);
    close(f);
    return 0;
}

// Printing records
void print_record(const Record *record)
{
    printf("%d|%s|%s|%s|%s|%d square fathoms|%d%% drying and decay\n", record->id, record->location, record->prod_site, record->plot, record->grape_type, record->area, record->dmg_perc);
}

void print_to_console(const RecordVector *vector)
{
    printf(FILE_HEADER);
    for (unsigned int i = 0; i < vector->current_size; ++i)
    {
        print_record(&vector->records[i]);
    }
}

int write_record_to_file(int fd, const Record *record)
{
    char buffer[MAX_STR_LEN * NUMBER_OF_FIELDS];
    int len = snprintf(buffer, sizeof(buffer), "%s|%s|%s|%s|%s|%d|%d\n", record->location,
                       record->prod_site, record->plot, record->grape_type, record->vineyard_type,
                       record->area, record->dmg_perc);

    if (len < 0)
    {
        fprintf(stderr, "Error when writing record %d back to file\n", record->id);
        return -1;
    }
    return (int)write(fd, buffer, len);
}

int save_data(const RecordVector *vector, const char *filename)
{
    if (vector->has_changed == 0)
    {
        printf("No changes detected in the data. Skipping disk write!\n");
        return 0;
    }

    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
    {
        fprintf(stderr, "Datafile '%s' not found\n", filename);
        return -1;
    }

    char buffer[MAX_STR_LEN * NUMBER_OF_FIELDS];

    // Write number of records to file
    int len = snprintf(buffer, sizeof(buffer), "%u\n", vector->current_size);
    write(fd, buffer, len);

    // write File header
    write(fd, FILE_HEADER, strlen(FILE_HEADER));

    // write record back to file
    for (unsigned int i = 0; i < vector->current_size; ++i)
    {
        if (write_record_to_file(fd, &vector->records[i]) < 0)
        {
            close(fd);
            return -1;
        }
    }
    printf("Changes saved!\n");
    close(fd);

    return 0;
}

// Handling modes
int read_string_input(const char *prompt, char *buffer, int max_len)
{
    printf("%s", prompt);

    if (fgets(buffer, max_len, stdin) == NULL)
    {
        return -1;
    }
    int len = strlen(buffer);

    // trim last new line
    if (len > 0 && buffer[len - 1] == '\n')
    {
        buffer[len - 1] = '\0';
    }
    else
    {
        // if there was no newline the user typed too much
        clear_input_buffer();
    }

    // Check actual length after trimming newline
    if (strlen(buffer) == 0)
    {
        fprintf(stderr, "Empty input field!\n");
        return -1;
    }
    return 0;
}

int record_cmp(const void *p, const void *q)
{
    Record *rp = (Record *)p;
    Record *rq = (Record *)q;
    return rp->id - rq->id;
}

Record *select_record(RecordVector *vector, int id)
{
    Record search_key;
    search_key.id = id;

    if (vector->is_sorted_by_id == 1)
    {
        return (Record *)bsearch(&search_key, vector->records, vector->current_size, sizeof(Record), record_cmp);
    }

    qsort(vector->records, vector->current_size, sizeof(Record), record_cmp);
    vector->is_sorted_by_id = 1;
    return (Record *)bsearch(&search_key, vector->records, vector->current_size, sizeof(Record), record_cmp);
}

void handle_add_mode(RecordVector *vector)
{
    Record record;

    // read string fields
    if (read_string_input("Enter Location: ", record.location, MAX_STR_LEN) < 0)
        return;
    if (read_string_input("Enter Production Site: ", record.prod_site, MAX_STR_LEN) < 0)
        return;
    if (read_string_input("Enter Plot: ", record.plot, MAX_STR_LEN) < 0)
        return;
    if (read_string_input("Enter Grape Type: ", record.grape_type, MAX_STR_LEN) < 0)
        return;
    if (read_string_input("Enter Vineyard Type: ", record.vineyard_type, MAX_STR_LEN) < 0)
        return;

    // read int fields
    printf("Enter Area (sq fathoms): ");
    if (scanf("%d", &record.area) != 1)
    {
        printf("Invalid area format. Cancelling addition.\n");
        return;
    }

    printf("Enter Damage Percentage (0-100): ");
    if (scanf("%d", &record.dmg_perc) != 1)
    {
        printf("Invalid percentage format. Cancelling addition.\n");
        return;
    }

    clear_input_buffer();

    record.id = ++current_id;

    // try adding new record
    if (add_record(vector, &record) != 0)
    {
        // decrement id generator back
        current_id--;

        printf("\nERROR: The following record could not be added:\n");
        print_record(&record);

        return;
    }
    printf("Record added successfully!\n ");
    return;
}

void handle_delete_mode(RecordVector *vector, int id)
{
    Record *record_item = select_record(vector, id);

    if (record_item == NULL)
    {
        printf("Record with ID '%d' not found!\n", id);
        return;
    }

    // calculate index to remove
    int idx = record_item - vector->records;
    int is_deleted = remove_record(vector, idx);

    if (is_deleted != 0)
    {
        fprintf(stderr, "Could not delete record with ID '%d'\n", id);
        return;
    }

    printf("Record with ID '%d' deleted successfully!\n", id);
    return;
}

void handle_update(RecordVector *vector, int id)
{
    Record *record_item = select_record(vector, id);

    if (record_item == NULL)
    {
        printf("Record with ID '%d' not found!\n", id);
        return;
    }

    // Create a temporary copy to prevent partial updates!
    Record temp_record = *record_item;

    printf("\n--- Update Record %d ---\n", id);
    printf("What would you like to update?\n");
    printf("1) Location\n");
    printf("2) Production Site\n");
    printf("3) Plot\n");
    printf("4) Grape Type\n");
    printf("5) Vineyard Type\n");
    printf("6) Area\n");
    printf("7) Damage Percentage\n");
    printf("A) Update ALL fields\n");
    printf("0) Cancel\n");
    printf("Enter your choice: ");

    // Read the choice as a character
    int choice = getchar();

    clear_input_buffer();

    int success = 1; // Flag to track if the input was valid

    switch (choice)
    {
    case '1':
        if (read_string_input("Enter New Location: ", temp_record.location, MAX_STR_LEN) < 0)
            success = 0;
        break;
    case '2':
        if (read_string_input("Enter New Production Site: ", temp_record.prod_site, MAX_STR_LEN) < 0)
            success = 0;
        break;
    case '3':
        if (read_string_input("Enter New Plot: ", temp_record.plot, MAX_STR_LEN) < 0)
            success = 0;
        break;
    case '4':
        if (read_string_input("Enter New Grape Type: ", temp_record.grape_type, MAX_STR_LEN) < 0)
            success = 0;
        break;
    case '5':
        if (read_string_input("Enter New Vineyard Type: ", temp_record.vineyard_type, MAX_STR_LEN) < 0)
            success = 0;
        break;
    case '6':
        printf("Enter New Area (sq fathoms): ");
        if (scanf("%d", &temp_record.area) != 1)
            success = 0;
        clear_input_buffer();
        break;
    case '7':
        printf("Enter New Damage Percentage (0-100): ");
        if (scanf("%d", &temp_record.dmg_perc) != 1)
            success = 0;
        clear_input_buffer();
        break;
    case 'A':
    case 'a':
        printf("\nUpdating ALL fields...\n");
        if (read_string_input("Enter New Location: ", temp_record.location, MAX_STR_LEN) < 0)
            success = 0;
        else if (read_string_input("Enter New Production Site: ", temp_record.prod_site, MAX_STR_LEN) < 0)
            success = 0;
        else if (read_string_input("Enter New Plot: ", temp_record.plot, MAX_STR_LEN) < 0)
            success = 0;
        else if (read_string_input("Enter New Grape Type: ", temp_record.grape_type, MAX_STR_LEN) < 0)
            success = 0;
        else if (read_string_input("Enter New Vineyard Type: ", temp_record.vineyard_type, MAX_STR_LEN) < 0)
            success = 0;
        else
        {
            printf("Enter New Area (sq fathoms): ");
            if (scanf("%d", &temp_record.area) != 1)
                success = 0;
            else
            {
                printf("Enter New Damage Percentage (0-100): ");
                if (scanf("%d", &temp_record.dmg_perc) != 1)
                    success = 0;
            }
            clear_input_buffer();
        }
        break;
    case '0':
    case 'C':
    case 'c':
        printf("Update canceled.\n");
        return;
    default:
        printf("Invalid choice! Canceling update.\n");
        return;
    }

    // if input was valid, commit the changes to the real memory and flag for saving
    if (success == 1)
    {
        *record_item = temp_record;
        vector->has_changed = 1;
        printf("Record with ID '%d' successfully updated!\n", id);
    }
    else
    {
        printf("Invalid input detected. Update canceled to protect data.\n");
    }
}

void handle_list_grape(RecordVector *vector)
{
    char search_term[MAX_STR_LEN];

    printf("\n--- Filter by Grape Type ---\n");
    if (read_string_input("Enter Grape Type to search for: ", search_term, MAX_STR_LEN) < 0)
    {
        return;
    }

    int match_count = 0;

    printf("\n");
    printf(FILE_HEADER);

    for (unsigned int i = 0; i < vector->current_size; ++i)
    {

        if (strcasecmp(vector->records[i].grape_type, search_term) == 0)
        {
            print_record(&vector->records[i]);
            match_count++;
        }
    }

    if (match_count == 0)
    {
        printf("No records found for Grape Type: '%s'\n", search_term);
    }
    else
    {
        printf("\nFound %d matching record(s).\n", match_count);
    }
}

void handle_list_location(RecordVector *vector)
{
    char search_term[MAX_STR_LEN];

    printf("\n--- Filter by Location ---\n");
    if (read_string_input("Enter Location to search for: ", search_term, MAX_STR_LEN) < 0)
    {
        return;
    }

    int match_count = 0;

    printf("\n");
    printf(FILE_HEADER);

    for (unsigned int i = 0; i < vector->current_size; ++i)
    {

        if (strcasecmp(vector->records[i].location, search_term) == 0)
        {
            print_record(&vector->records[i]);
            match_count++;
        }
    }

    if (match_count == 0)
    {
        printf("No records found for Location: '%s'\n", search_term);
    }
    else
    {
        printf("\nFound %d matching record(s).\n", match_count);
    }
}

void signal_handler(int sig_num)
{
    if (sig_num == SIGUSR1)
    {
        // SIGUSR1 means an officer is ready
        officers_ready_count++;
    }
    else if (sig_num == SIGUSR2)
    {
        // SIGUSR2 means an officer is finished
        officers_done_count++;
    }
}

void run_destruction_officer(int read_fd, pid_t parent_pid)
{
    // Inform the parent that the child is ready
    kill(parent_pid, SIGUSR1);

    // read the bytes from the pipe
    Record incoming_record;

    while (read(read_fd, &incoming_record, sizeof(Record)) > 0)
    {

        printf("\n[DESTRUCTION OFFICER]: 'Dear Chief Engineer of the %s plot, %s, %s Wine Community. "
               "By order of the national vineyard inspector, within the framework of the control measures "
               "against Flavescence dorée, I hereby request the immediate destruction of the plot.'\n",
               incoming_record.grape_type, incoming_record.plot, incoming_record.location);
    }

    // Cleanup end terminate
    close(read_fd);
    kill(parent_pid, SIGUSR2);

    exit(0);
}

void run_control_officer(int read_fd, pid_t parent_pid)
{
    // Inform the parent that the child is ready
    kill(parent_pid, SIGUSR1);

    // read the bytes from the pipe
    Record incoming_record;

    while (read(read_fd, &incoming_record, sizeof(Record)) > 0)
    {

        printf("\n[CONTROL OFFICER]: 'Dear Chief Engineer of the %s plot, %s, %s Wine Community. "
               "The large national spring treatment is about to start. I request that no local spraying "
               "or protective measures be initiated.'\n",
               incoming_record.grape_type, incoming_record.plot, incoming_record.location);
    }

    // Cleanup end terminate
    close(read_fd);
    kill(parent_pid, SIGUSR2);

    exit(0);
}

void handle_inspect_mode(RecordVector *vector)
{
    printf("\n[INSPECTOR]: Starting Spring Inspection Campaign...\n");

    // Reset signal counters 
    officers_ready_count = 0;
    officers_done_count = 0;

    // Register the signal handler
    signal(SIGUSR1, signal_handler);
    signal(SIGUSR2, signal_handler);

    // Create the pipes
    int pipe_dest[2];
    int pipe_ctrl[2];

    if (pipe(pipe_dest) == -1 || pipe(pipe_ctrl) == -1)
    {
        perror("Failed to create pipes");
        return;
    }

    // Hire the Destruction Officer 
    pid_t pid_dest = fork();
    if (pid_dest < 0) { perror("Fork failed"); return; }
    if (pid_dest == 0)
    {
         // Child never write,s only reads
        close(pipe_dest[1]);
        close(pipe_ctrl[0]);
        close(pipe_ctrl[1]); 
        
        run_destruction_officer(pipe_dest[0], getppid()); 
    }

    // Hire the Control Officer 
    pid_t pid_ctrl = fork();
    if (pid_ctrl < 0) { perror("Fork failed"); return; }
    if (pid_ctrl == 0) 
    {
        // Child never write,s only reads
        close(pipe_ctrl[1]); 
        close(pipe_dest[0]); 
        close(pipe_dest[1]);
        
        run_control_officer(pipe_ctrl[0], getppid());
    }

    // Parent never reads, only writes
    close(pipe_dest[0]); 
    close(pipe_ctrl[0]); 

    // Wait for both children to signal they are ready
    printf("[INSPECTOR]: Waiting for officers to report ready...\n");
    while (officers_ready_count < 2) 
    {
       usleep(100);  
    }
    printf("[INSPECTOR]: Both officers are ready. Transmitting data...\n");

    // Filter the data, Transmit, and Delete Destroyed Plots
    int destroyed_count = 0;
    int treated_count = 0;

    for (unsigned int i = 0; i < vector->current_size; ) 
    {
        if (vector->records[i].dmg_perc >= TARGET_DAMAGE_PERCENTAGE) 
        {
            // Send to Destruction Officer
            write(pipe_dest[1], &vector->records[i], sizeof(Record));
            
            // Delete the record from the Parent's memory
            remove_record(vector, i);
            destroyed_count++;
           
        } 
        else 
        {
            // Send to Control Officer
            write(pipe_ctrl[1], &vector->records[i], sizeof(Record));
            treated_count++;
            
            i++; 
        }
    }

    // Close the write ends
    close(pipe_dest[1]);
    close(pipe_ctrl[1]);

    // Wait for children to finish their jobs
    printf("\n[INSPECTOR]: Data transmitted. Waiting for field operations to finish...\n");
    while (officers_done_count < 2) 
    {
        usleep(100);
    }

    // Reap the zombie processes 
    wait(NULL);
    wait(NULL);

    // Final output 
    printf("\n==========================================\n");
    printf("   MINISTRY OF AGRICULTURE STATUS REPORT  \n");
    printf("==========================================\n");
    printf("Total vineyards inspected: %d\n", destroyed_count + treated_count);
    printf("Vineyards destroyed:       %d\n", destroyed_count);
    printf("Vineyards treated:         %d\n", treated_count);
    printf("==========================================\n");
}