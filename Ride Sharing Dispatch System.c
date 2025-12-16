#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <time.h>
#include <string.h>
#include <stdbool.h>


#define NUM_LOCATIONS 9
#define MAX_LOCATION_NAME 20


typedef struct {
    int id;
    char name[MAX_LOCATION_NAME];
} Location;


typedef struct {
    int from;
    int to;
    int distance;
    int fare;
} Route;


Location locations[NUM_LOCATIONS] = {
    {0, "Banani"}, {1, "Gulshan"}, {2, "Mirpur"},
    {3, "Badda"}, {4, "Dhanmondi"}, {5, "Uttara"},
    {6, "Mohakhali"}, {7, "Baridhara"}, {8, "Motijheel"},
    {9, "Mohammadpur"}
};


#define NUM_ROUTES 45
Route routes[NUM_ROUTES] = {
    // Banani routes (0-8)
    {0, 1, 2, 200}, {0, 2, 6, 350}, {0, 3, 4, 250},
    {0, 4, 8, 450}, {0, 5, 10, 550}, {0, 6, 1, 150},
    {0, 7, 3, 220}, {0, 8, 12, 700}, {0, 9, 7, 400},

    // Gulshan routes (9-16)
    {1, 2, 8, 450}, {1, 3, 2, 180}, {1, 4, 9, 500},
    {1, 5, 9, 500}, {1, 6, 3, 200}, {1, 7, 1, 120},
    {1, 8, 11, 650}, {1, 9, 10, 550},

    // Mirpur routes (17-23)
    {2, 3, 10, 550}, {2, 4, 5, 300}, {2, 5, 7, 420},
    {2, 6, 6, 350}, {2, 7, 9, 520}, {2, 8, 13, 750},
    {2, 9, 4, 250},

    // Badda routes (24-29)
    {3, 4, 10, 550}, {3, 5, 8, 450}, {3, 6, 4, 260},
    {3, 7, 2, 150}, {3, 8, 9, 500}, {3, 9, 11, 620},

    // Dhanmondi routes (30-34)
    {4, 5, 12, 700}, {4, 6, 6, 330}, {4, 7, 9, 520},
    {4, 8, 6, 350}, {4, 9, 3, 150},

    // Uttara routes (35-38)
    {5, 6, 8, 460}, {5, 7, 10, 550}, {5, 8, 15, 800},
    {5, 9, 13, 730},

    // Mohakhali routes (39-41)
    {6, 7, 3, 200}, {6, 8, 8, 480}, {6, 9, 5, 300},

    // Baridhara routes (42-43)
    {7, 8, 10, 560}, {7, 9, 11, 600},

    // Motijheel to Mohammadpur (44)
    {8, 9, 9, 520}
};


#define MAX_QUEUE 5


#define MAX_DRIVERS 3


#define PRIORITY_VIP 1


typedef struct {
    int passenger_id;
    int priority;
    int from_location;
    int to_location;
    int distance;
    int fare;
} RideRequest;


RideRequest ride_queue[MAX_QUEUE];
int queue_front = 0;
int queue_rear = 0;
int queue_count = 0;


int driver_is_free[MAX_DRIVERS];
int driver_total_rides[MAX_DRIVERS];
int driver_current_passenger[MAX_DRIVERS];
int driver_current_distance[MAX_DRIVERS];


pthread_mutex_t queue_mutex;
pthread_mutex_t driver_mutex;


sem_t semaphore_rides;
sem_t semaphore_drivers;


int next_passenger_id = 1;
int program_running = 1;


void clear_input_buffer() {
    int c;
    while ((c = getchar()) != '\n' && c != EOF) {

    }
}


void safe_print(const char *message) {
    printf("%s", message);
    fflush(stdout);
}


int safe_input(const char *prompt, int min, int max) {
    int value;
    int result;

    while (1) {
        printf("%s", prompt);
        fflush(stdout);

        result = scanf("%d", &value);
        clear_input_buffer();

        if (result == 1 && value >= min && value <= max) {
            break;
        }

        printf("Invalid input. Please enter a number between %d and %d.\n", min, max);
    }

    return value;
}


int add_ride_to_queue(RideRequest request) {
    pthread_mutex_lock(&queue_mutex);


    if (queue_count >= MAX_QUEUE) {
        pthread_mutex_unlock(&queue_mutex);
        return 0;
    }


    ride_queue[queue_rear] = request;
    queue_rear = (queue_rear + 1) % MAX_QUEUE;
    queue_count++;

    pthread_mutex_unlock(&queue_mutex);
    return 1;
}


int find_highest_priority_index() {
    pthread_mutex_lock(&queue_mutex);


    if (queue_count == 0) {
        pthread_mutex_unlock(&queue_mutex);
        return -1;
    }

    int best_index = queue_front;
    int current_index = queue_front;


    for (int i = 0; i < queue_count; i++) {

        if (ride_queue[current_index].priority > ride_queue[best_index].priority) {
            best_index = current_index;
        }
        current_index = (current_index + 1) % MAX_QUEUE;
    }

    pthread_mutex_unlock(&queue_mutex);
    return best_index;
}


RideRequest remove_request_at_index(int target_index) {
    RideRequest empty_request = {0, 0, 0};

    pthread_mutex_lock(&queue_mutex);


    if (queue_count == 0) {
        pthread_mutex_unlock(&queue_mutex);
        return empty_request;
    }


    RideRequest removed_request = ride_queue[target_index];


    int current_pos = target_index;

    for (int i = 0; i < queue_count - 1; i++) {

        int next_pos = (current_pos + 1) % MAX_QUEUE;


        ride_queue[current_pos] = ride_queue[next_pos];


        current_pos = next_pos;
    }


    queue_rear = (queue_rear - 1 + MAX_QUEUE) % MAX_QUEUE;


    queue_count--;

    pthread_mutex_unlock(&queue_mutex);
    return removed_request;
}


int find_and_assign_driver(int passenger_id, int distance) {
    pthread_mutex_lock(&driver_mutex);

    int assigned_driver = -1;


    for (int i = 0; i < MAX_DRIVERS; i++) {
        if (driver_is_free[i] == 1) {

            driver_is_free[i] = 0;
            driver_total_rides[i]++;
            driver_current_passenger[i] = passenger_id;
            driver_current_distance[i] = distance;
            assigned_driver = i;
            break;
        }
    }

    pthread_mutex_unlock(&driver_mutex);
    return assigned_driver;
}


void free_driver(int driver_id) {
    pthread_mutex_lock(&driver_mutex);

    driver_is_free[driver_id] = 1;
    driver_current_passenger[driver_id] = 0;
    driver_current_distance[driver_id] = 0;

    pthread_mutex_unlock(&driver_mutex);
}

typedef struct {
    int driver_id;
    int passenger_id;
    int distance;
} RideTask;


void* execute_ride(void* argument) {
    RideTask* task = (RideTask*)argument;

    int driver = task->driver_id;
    int passenger = task->passenger_id;
    int distance = task->distance;


    char start_message[200];
    sprintf(start_message, "Driver %d started ride for Passenger %d (distance: %d km)\n",
            driver, passenger, distance);
    safe_print(start_message);


    sleep(distance * 5);


    free_driver(driver);


    sem_post(&semaphore_drivers);


    char end_message[200];
    sprintf(end_message, "Driver %d completed ride for Passenger %d\n", driver, passenger);
    safe_print(end_message);


    free(task);

    return NULL;
}

void* dispatcher_thread(void* argument) {
    (void)argument;

    while (1) {

        sem_wait(&semaphore_drivers);


        if (!program_running) {
            break;
        }


        sem_wait(&semaphore_rides);


        if (!program_running) {
            sem_post(&semaphore_drivers);
            break;
        }


        RideRequest ride;
        int priority_index = find_highest_priority_index();

        if (priority_index == -1) {

            sem_post(&semaphore_drivers);
            continue;
        }

        ride = remove_request_at_index(priority_index);


        if (ride.passenger_id == 0) {

            sem_post(&semaphore_drivers);
            continue;
        }


        if (ride.priority == PRIORITY_VIP) {
            char vip_message[200];
            sprintf(vip_message, "VIP Passenger %d is being prioritized\n", ride.passenger_id);
            safe_print(vip_message);
        }


        int driver_id = find_and_assign_driver(ride.passenger_id, ride.distance);

        if (driver_id == -1) {

            sem_post(&semaphore_drivers);
            continue;
        }


        char assign_message[200];
        sprintf(assign_message, "Assigned Driver %d to Passenger %d (priority: %d, distance: %d km)\n",
                driver_id, ride.passenger_id, ride.priority, ride.distance);
        safe_print(assign_message);


        RideTask* task = (RideTask*)malloc(sizeof(RideTask));
        if (task == NULL) {

            safe_print("ERROR: Memory allocation failed for ride task\n");
            free_driver(driver_id);
            sem_post(&semaphore_drivers);
            continue;
        }

        task->driver_id = driver_id;
        task->passenger_id = ride.passenger_id;
        task->distance = ride.distance;

        pthread_t ride_thread;
        int create_result = pthread_create(&ride_thread, NULL, execute_ride, (void*)task);

        if (create_result != 0) {

            safe_print("ERROR: Failed to create ride thread\n");
            free(task);
            free_driver(driver_id);
            sem_post(&semaphore_drivers);
            continue;
        }

        pthread_detach(ride_thread);
    }

    return NULL;
}


void display_menu() {
    printf("\n========== Ride Simulator ==========\n");
    printf("1. Request a ride\n");
    printf("2. View current queue\n");
    printf("3. View driver status\n");
    printf("4. Exit program\n");
    printf("=================================\n");
    printf("Enter your choice (1-4): ");
    fflush(stdout);
}


bool find_route(int from, int to, int* distance, int* fare) {

    if (from == to) {
        printf("\nSource and destination cannot be the same!\n");
        return false;
    }


    for (int i = 0; i < NUM_ROUTES; i++) {
        if ((routes[i].from == from && routes[i].to == to) ||
            (routes[i].from == to && routes[i].to == from)) {
            *distance = routes[i].distance;
            *fare = routes[i].fare;
            return true;
        }
    }

    printf("\nNo direct route found between %s and %s\n",
           locations[from].name, locations[to].name);
    return false;
}


void display_locations() {
    printf("\nAvailable Locations:\n");
    for (int i = 0; i < NUM_LOCATIONS; i++) {
        printf("%d. %s\n", i + 1, locations[i].name);
    }
}


void request_ride() {

    pthread_mutex_lock(&queue_mutex);
    int current_count = queue_count;
    pthread_mutex_unlock(&queue_mutex);

    if (current_count >= MAX_QUEUE) {
        printf("\nQueue is full! Cannot accept more ride requests.\n");
        return;
    }

    int from, to, distance, fare;


    display_locations();
    printf("\nEnter source location number: ");
    if (scanf("%d", &from) != 1 || from < 1 || from > NUM_LOCATIONS) {
        clear_input_buffer();
        printf("Invalid source location!\n");
        return;
    }
    from--;


    display_locations();
    printf("\nEnter destination location number: ");
    if (scanf("%d", &to) != 1 || to < 1 || to > NUM_LOCATIONS) {
        clear_input_buffer();
        printf("Invalid destination location!\n");
        return;
    }
    to--;

    if (!find_route(from, to, &distance, &fare)) {
        return;
    }

    int priority;


    printf("\nEnter priority (0 for Normal, 1 for VIP): ");
    fflush(stdout);

    if (scanf("%d", &priority) != 1) {
        clear_input_buffer();
        printf("Invalid input! Please enter a number.\n");
        return;
    }


    if (priority != 0 && priority != 1) {
        printf("Invalid priority! Must be 0 (Normal) or 1 (VIP).\n");
        clear_input_buffer();
        return;
    }


    int passenger_id = next_passenger_id++;
    RideRequest request;
    request.passenger_id = passenger_id;
    request.priority = priority;
    request.from_location = from;
    request.to_location = to;
    request.distance = distance;
    request.fare = fare;


    if (!add_ride_to_queue(request)) {
        printf("Failed to add ride to queue!\n");
        return;
    }


    printf("\nRide request created for Passenger %d\n", passenger_id);
    printf("From: %s\n", locations[from].name);
    printf("To: %s\n", locations[to].name);
    printf("Priority: %s\n", priority == PRIORITY_VIP ? "VIP" : "Normal");
    printf("Distance: %d km\n", distance);
    printf("Fare: %d Taka\n", fare);


    sem_post(&semaphore_rides);
}


void view_queue_status() {
    printf("\n========== Queue Status ==========\n");

    pthread_mutex_lock(&queue_mutex);

    printf("Rides waiting in queue: %d / %d\n", queue_count, MAX_QUEUE);

    if (queue_count > 0) {
        printf("\nWaiting Requests:\n");
        printf("%-8s %-12s %-15s %-10s %-8s %-10s\n",
               "Passenger", "From", "To", "Priority", "Distance", "Fare");
        printf("-------------------------------------------------------------\n");

        int index = queue_front;
        for (int i = 0; i < queue_count; i++) {
            printf("%-8d %-12s %-15s %-10s %-8d %-10d\n",
                   ride_queue[index].passenger_id,
                   locations[ride_queue[index].from_location].name,
                   locations[ride_queue[index].to_location].name,
                   ride_queue[index].priority == PRIORITY_VIP ? "VIP" : "Normal",
                   ride_queue[index].distance,
                   ride_queue[index].fare);
            index = (index + 1) % MAX_QUEUE;
        }
    } else {
        printf("\nNo rides waiting in queue.\n");
    }

    pthread_mutex_unlock(&queue_mutex);


    pthread_mutex_lock(&driver_mutex);

    int active_count = 0;

    for (int i = 0; i < MAX_DRIVERS; i++) {
        if (driver_is_free[i] == 0 && driver_current_passenger[i] != 0) {
            if (active_count == 0) {
                printf("\nActive Rides:\n");
                printf("%-10s %-12s %-12s\n", "Driver", "Passenger", "Distance");
                printf("------------------------------------------\n");
            }
            printf("%-10d %-12d %-12d km\n",
                   i, driver_current_passenger[i], driver_current_distance[i]);
            active_count++;
        }
    }

    if (active_count == 0) {
        printf("\nNo active rides at the moment.\n");
    }

    pthread_mutex_unlock(&driver_mutex);
    printf("==================================\n");
}


void view_driver_status() {
    printf("\n========== Driver Status ==========\n");

    pthread_mutex_lock(&driver_mutex);

    printf("%-10s %-12s %-15s\n", "Driver", "Status", "Total Rides");
    printf("------------------------------------------\n");

    for (int i = 0; i < MAX_DRIVERS; i++) {
        printf("%-10d %-12s %-15d\n",
               i,
               driver_is_free[i] ? "FREE" : "BUSY",
               driver_total_rides[i]);
    }

    pthread_mutex_unlock(&driver_mutex);
    printf("===================================\n");
}


int main() {

    srand(time(NULL));

    printf("\n========================================\n");
    printf("  Ride Simulator Starting...\n");
    printf("========================================\n");
    printf("Max Queue Size: %d\n", MAX_QUEUE);
    printf("Number of Drivers: %d\n", MAX_DRIVERS);
    printf("========================================\n\n");


    pthread_mutex_init(&queue_mutex, NULL);
    pthread_mutex_init(&driver_mutex, NULL);



    sem_init(&semaphore_rides, 0, 0);
    sem_init(&semaphore_drivers, 0, MAX_DRIVERS);


    for (int i = 0; i < MAX_DRIVERS; i++) {
        driver_is_free[i] = 1;
        driver_total_rides[i] = 0;
        driver_current_passenger[i] = 0;
        driver_current_distance[i] = 0;
    }


    pthread_t dispatcher;
    pthread_create(&dispatcher, NULL, dispatcher_thread, NULL);


    int user_choice = 0;

    while (1) {
        display_menu();


        if (scanf("%d", &user_choice) != 1) {

            clear_input_buffer();
            printf("\nInvalid input! Please enter a number between 1 and 4.\n");
            continue;
        }


        clear_input_buffer();


        if (user_choice == 1) {
            request_ride();
        }
        else if (user_choice == 2) {
            view_queue_status();
        }
        else if (user_choice == 3) {
            view_driver_status();
        }
        else if (user_choice == 4) {
            printf("\nShutting down Ride Simulator...\n");
            printf("Thank you for using the simulator!\n\n");


            program_running = 0;


            sem_post(&semaphore_drivers);
            sem_post(&semaphore_rides);


            pthread_join(dispatcher, NULL);


            pthread_mutex_destroy(&queue_mutex);
            pthread_mutex_destroy(&driver_mutex);

            sem_destroy(&semaphore_rides);
            sem_destroy(&semaphore_drivers);

            printf("Cleanup complete. Exiting.\n");
            exit(0);
        }
        else {
            printf("\nInvalid choice! Please enter a number between 1 and 4.\n");
        }


        sleep(1);
    }

    return 0;
}

