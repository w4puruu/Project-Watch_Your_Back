#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <signal.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/wait.h>

#include "my_ioctl.h"

#define DEV_LED "/dev/led"
#define DEV_SW1 "/dev/switch1"
#define DEV_SW2 "/dev/switch2"
#define DEV_US1 "/dev/us1"
#define DEV_US2 "/dev/us2"
#define DEV_BUZZER "/dev/buzzer"
#define DEV_MOTOR "/dev/motor"

int fd_led, fd_sw1, fd_sw2, fd_us1,fd_us2,fd_buzzer, fd_motor;
int event = 0;

static volatile sig_atomic_t main_state = 1;

static void sig_handler(int signo){
	main_state = 0;
}

static int	main_init_open(void){
	fd_led = open(DEV_LED, O_RDWR);
	if (fd_led == -1) {
		printf("apptest: open %s failed: %s\n", DEV_LED, strerror(errno));
		return EXIT_FAILURE;
	}

	fd_sw1 = open(DEV_SW1, O_RDONLY);
	if (fd_sw1 == -1) {
		printf("apptest: open %s failed: %s\n", DEV_SW1, strerror(errno));
		close(fd_sw1);
		return EXIT_FAILURE;
	}
	fd_sw2 = open(DEV_SW2, O_RDONLY);
	if (fd_sw2 == -1) {
		printf("apptest: open %s failed: %s\n", DEV_SW2, strerror(errno));
		close(fd_sw2);
		return EXIT_FAILURE;
	}
	fd_us1 = open(DEV_US1, O_RDONLY);
	if (fd_us1 == -1) {
		printf("apptest: open %s failed: %s\n", DEV_US1, strerror(errno));
		close(fd_us1);
		return EXIT_FAILURE;
	}
	fd_us2 = open(DEV_US2, O_RDONLY);
	if (fd_us2 == -1) {
		printf("apptest: open %s failed: %s\n", DEV_US2, strerror(errno));
		close(fd_us2);
		return EXIT_FAILURE;
	}
	fd_buzzer = open(DEV_BUZZER, O_WRONLY);
	if (fd_buzzer == -1) {
		printf("apptest: open %s failed: %s\n", DEV_BUZZER, strerror(errno));
		close(fd_buzzer);
		return EXIT_FAILURE;
	}
	fd_motor = open(DEV_MOTOR, O_WRONLY);
	if (fd_motor == -1) {
		printf("apptest: open %s failed: %s\n", DEV_MOTOR,	 strerror(errno));
		close(fd_motor);
		return EXIT_FAILURE;
	}
	return 0;
}

static void	main_init_welcome(void){
	ioctl(fd_led, MY_IOCTL_CMD_LED_OFF);
	ioctl(fd_sw2, MY_IOCTL_CMD_IRQ2_EN);
	ioctl(fd_motor, MY_IOCTL_CMD_MOTOR_IDLE);

	printf("시동 - 주행중\n");
}

static void	main_exit(void){
	ioctl(fd_led, MY_IOCTL_CMD_LED_OFF);
	ioctl(fd_sw2, MY_IOCTL_CMD_IRQ2_DIS);
	ioctl(fd_motor, MY_IOCTL_CMD_MOTOR_IDLE);

	close(fd_motor);
	close(fd_buzzer);
	close(fd_us2);
	close(fd_us1);
	close(fd_sw2);
	close(fd_sw1);
	close(fd_led);

	printf("\n주차 종료\n");
}
typedef struct {
    int mode;         
    double us1_min_dist_cm; 
    double us2_min_dist_cm; 
    int rapid_approach; 
} shared_state_t;

static shared_state_t s_state = { .mode = 0, .us1_min_dist_cm = 400.0, .us2_min_dist_cm = 400.0, .rapid_approach = 0 };
static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;

static int get_median_5(const int arr[5]) {
    int temp[5];
    for (int i = 0; i < 5; i++) {
        temp[i] = arr[i];
    }
    for (int i = 1; i < 5; i++) {
        int key = temp[i];
        int j = i - 1;
        while (j >= 0 && temp[j] > key) {
            temp[j + 1] = temp[j];
            j--;
        }
        temp[j + 1] = key;
    }
    return temp[2];
}
static void *thread_func_us1(void *arg) {
    int dist[5] = {0};
    int idx = 0;
    int valid_cnt = 0; 
    int raw_us = 0;   

    while (main_state) {
        if (ioctl(fd_us1, MY_IOCTL_CMD_GET_DIST, &raw_us) == 0) {
            int d1 = raw_us / 58; 
            if (d1 > 2 && d1 <= 400) {
                dist[idx] = d1;
                idx = (idx + 1) % 5;
                if (valid_cnt < 5) valid_cnt++;

                if (valid_cnt == 5) {
                    int med_d = get_median_5(dist);

                    pthread_mutex_lock(&state_lock);
                    s_state.us1_min_dist_cm = med_d;
                    pthread_mutex_unlock(&state_lock);
                }
            }
        } else {
            printf("센서1 거리 측정 실패\n");
        }
        usleep(60000); 
    }
    return NULL;
}
static void *thread_func_us2(void *arg) {
    int dist[5] = {0};
    int idx = 0;
    int valid_cnt = 0;
    int raw_us = 0;   

    while (main_state) {
        if (ioctl(fd_us2, MY_IOCTL_CMD_GET_DIST, &raw_us) == 0) {
            int d2 = raw_us / 58; 

            if (d2 > 2 && d2 <= 400) {
                dist[idx] = d2;
                idx = (idx + 1) % 5; 
                if (valid_cnt < 5) valid_cnt++;

                if (valid_cnt == 5) {
                    int med_d2 = get_median_5(dist);
					int med_d1;

                    pthread_mutex_lock(&state_lock);
                    s_state.us2_min_dist_cm = med_d2;
					med_d1 = s_state.us1_min_dist_cm;
                    pthread_mutex_unlock(&state_lock);

                    printf("센서1: %d, 센서2: %d cm\n", med_d1, med_d2);
                }
            }
        } else {
            printf("센서2 거리 측정 실패\n");
        }
        usleep(60000); 
    }
    return NULL;
}
static void *thread_func_sw1(void *arg){
	while(main_state){
		ssize_t n = read(fd_sw1, &event, sizeof(int));
		if (n < 0) {
				if (errno == EINTR)
					break;
				printf("apptest: read error: %s\n", strerror(errno));
				break;
			}

		if (n == sizeof(int) && event == 1) {
			pthread_mutex_lock(&state_lock);
			s_state.mode = !s_state.mode; 
			pthread_mutex_unlock(&state_lock);
				if (s_state.mode == 0) {
				printf("주행 모드로 전환\n");
				ioctl(fd_motor, MY_IOCTL_CMD_MOTOR_UP);
			} else {
				printf("주차 모드로 전환\n");
				pthread_mutex_lock(&state_lock);
				s_state.rapid_approach = 0;
				pthread_mutex_unlock(&state_lock);
				ioctl(fd_motor, MY_IOCTL_CMD_MOTOR_DOWN);
			}
		}
		usleep(10000);
	}
	return NULL;
}
static void *thread_func_led(void *arg) {
    while (main_state) {
        int cur_mode, rapid_approach;
        double dist;

        pthread_mutex_lock(&state_lock);
        cur_mode = s_state.mode;
        rapid_approach = s_state.rapid_approach;
        dist = (s_state.us1_min_dist_cm < s_state.us2_min_dist_cm) ? s_state.us1_min_dist_cm : s_state.us2_min_dist_cm;
        pthread_mutex_unlock(&state_lock);

        if (cur_mode == 0) {
            if (rapid_approach) {
                write(fd_led, "R", 1);
                usleep(150000);
                ioctl(fd_led, MY_IOCTL_CMD_LED_R_OFF);
                usleep(150000);
            } else {
                write(fd_led, "B", 1);
                usleep(50000);
            }
        } else {
			write(fd_led, "G", 1);
            if (dist <= 5.0) {
                write(fd_led, "R", 1);
                usleep(100000);
                ioctl(fd_led, MY_IOCTL_CMD_LED_R_OFF);
                usleep(100000);
            } 
			else if(5.0 < dist && dist <= 10.0){
                write(fd_led, "R", 1);
                usleep(200000);
                ioctl(fd_led, MY_IOCTL_CMD_LED_R_OFF);
                usleep(200000);
            }
			else if(10.0 < dist && dist <= 15.0){
                write(fd_led, "R", 1);
                usleep(300000);
                ioctl(fd_led, MY_IOCTL_CMD_LED_R_OFF);
                usleep(300000);
            }
        }
    }
    return NULL;
}
static void *thread_func_buzzer(void *arg) {
    while (main_state) {
        int cur_mode, rapid_approach;
        double dist;

        pthread_mutex_lock(&state_lock);
        cur_mode = s_state.mode;
        rapid_approach = s_state.rapid_approach;
        dist = (s_state.us1_min_dist_cm < s_state.us2_min_dist_cm)
               ? s_state.us1_min_dist_cm : s_state.us2_min_dist_cm;
        pthread_mutex_unlock(&state_lock);

        if (cur_mode == 0 && rapid_approach) {
            int freq = 1500;
            printf("!!! [급접근 경보 발동] !!!\n");
            ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_ON, &freq);

            for (int i = 0; i < 30 && main_state; i++) {
                pthread_mutex_lock(&state_lock);
                int still_rapid = (s_state.mode == 0 && s_state.rapid_approach);
                pthread_mutex_unlock(&state_lock);
                if (!still_rapid)
                    break;
                usleep(100000);
            }

            ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_OFF);

            pthread_mutex_lock(&state_lock);
            s_state.rapid_approach = 0;
            pthread_mutex_unlock(&state_lock);
        }
        else if (cur_mode == 1) {
            if (dist <= 5.0) {
                int freq = 2500;
                ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_ON, &freq);
                usleep(100000);
                ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_OFF);
                usleep(100000);
            } else if (5.0 < dist && dist <= 10.0) {
                int freq = 1800;
                ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_ON, &freq);
                usleep(200000);
                ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_OFF);
                usleep(200000);
            } else if (10.0 < dist && dist <= 15.0) {
                int freq = 1000;
                ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_ON, &freq);
                usleep(300000);
                ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_OFF);
                usleep(300000);
            } else {
                ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_OFF);
                usleep(50000);
            }
        } else {
            ioctl(fd_buzzer, MY_IOCTL_CMD_BUZZER_OFF);
            usleep(50000);
        }
    }
    return NULL;
}
#define RAPID_HIST_LEN     5   
#define RAPID_DROP_CM      8.0  
#define RAPID_MAX_DIST_CM  120.0   

static void *thread_func_rapid(void *arg)
{
	(void)arg;
	
	usleep(500000);

	double dist_arr[RAPID_HIST_LEN];
	int arr_cnt = 0;
	int stack = 0;
	double prev_avg = 0.0;
	double last_valid_min = 400.0;

	while (main_state) {
		int cur_mode, cur_rapid;
		double d1, d2;

		pthread_mutex_lock(&state_lock);
		cur_mode  = s_state.mode;
		d1        = s_state.us1_min_dist_cm;
		d2        = s_state.us2_min_dist_cm;
		cur_rapid = s_state.rapid_approach;
		pthread_mutex_unlock(&state_lock);

		if (cur_mode != 0 || cur_rapid == 1) {
			arr_cnt = 0;
			stack = 0;
			usleep(50000);
			continue;
		}

		double min_d = (d1 < d2) ? d1 : d2;
		
		if (arr_cnt < RAPID_HIST_LEN) {
			dist_arr[arr_cnt++] = min_d;
			last_valid_min = min_d;
			usleep(80000);
			continue;
		}

		double sum = 0.0;
		for (int i = 0; i < RAPID_HIST_LEN; i++)
			sum += dist_arr[i];
		double cur_avg = sum / RAPID_HIST_LEN;

		if (stack == 0) {
			if (min_d <= RAPID_MAX_DIST_CM && (cur_avg - min_d) >= RAPID_DROP_CM) {
				stack = 1;
				prev_avg = cur_avg; 
			}
		} else {
			if (min_d <= RAPID_MAX_DIST_CM &&
			    (prev_avg - min_d) >= RAPID_DROP_CM &&
			    min_d <= last_valid_min + 2.0) {
				stack++;
			} else {
				stack = 0; 
			}
		}

		if (stack >= 3) {
			pthread_mutex_lock(&state_lock);
			if (s_state.mode == 0)
				s_state.rapid_approach = 1;
			pthread_mutex_unlock(&state_lock);

			stack = 0;
			arr_cnt = 0;
			usleep(80000);
			continue;
		}

		for (int i = 0; i < RAPID_HIST_LEN - 1; i++)
			dist_arr[i] = dist_arr[i + 1];
		dist_arr[RAPID_HIST_LEN - 1] = min_d;
		last_valid_min = min_d;

		usleep(80000); 
	}
	return NULL;
}

#define SETUP_JOG_STEPS       55     
#define SETUP_SIMUL_WINDOW_US 150000  

static void main_setup_idle(void)
{
	int s_sw1, s_sw2, s_motor;
	int e1 = 0, e2 = 0, steps = 0;

	s_sw1 = open(DEV_SW1, O_RDONLY);
	s_sw2 = open(DEV_SW2, O_RDONLY);
	s_motor = open(DEV_MOTOR, O_WRONLY);
	if (s_sw1 == -1 || s_sw2 == -1 || s_motor == -1) {
		printf("apptest: setup open failed: %s\n", strerror(errno));
		exit(EXIT_FAILURE);
	}

	signal(SIGTERM, SIG_IGN);
	ioctl(s_sw1, MY_IOCTL_CMD_IRQ1_EN);
	ioctl(s_sw2, MY_IOCTL_CMD_IRQ2_EN);

	read(s_sw1, &e1, sizeof(int));
	read(s_sw2, &e2, sizeof(int));

	printf("세팅: SW1 = UP, SW2 = DOWN, 동시에 누르면 현재 위치를 idle로 확정\n");
	fflush(stdout);

	while (1) {
		int p1 = 0, p2 = 0;
		e1 = 0;
		e2 = 0;

		if (read(s_sw1, &e1, sizeof(int)) == sizeof(int) && e1 == 1)
			p1 = 1;
		if (read(s_sw2, &e2, sizeof(int)) == sizeof(int) && e2 == 1)
			p2 = 1;

		if (p1 || p2) {
			usleep(SETUP_SIMUL_WINDOW_US);

			if (!p1) {
				e1 = 0;
				if (read(s_sw1, &e1, sizeof(int)) == sizeof(int) && e1 == 1)
					p1 = 1;
			}
			if (!p2) {
				e2 = 0;
				if (read(s_sw2, &e2, sizeof(int)) == sizeof(int) && e2 == 1)
					p2 = 1;
			}

			if (p1 && p2) {
				if (ioctl(s_motor, MY_IOCTL_CMD_MOTOR_SET_IDLE) < 0) {
					printf("apptest: set_idle failed: %s\n", strerror(errno));
				} else {
					printf("idle 각도 설정 완료\n");
					fflush(stdout);
				}
				break;
			}

			steps = p1 ? -SETUP_JOG_STEPS : SETUP_JOG_STEPS;
			if (ioctl(s_motor, MY_IOCTL_CMD_MOTOR_STEP, &steps) < 0) {
				printf("apptest: motor step failed: %s\n", strerror(errno));
			}
		}

		usleep(10000); 
	}

	ioctl(s_sw1, MY_IOCTL_CMD_IRQ1_DIS);
	ioctl(s_sw2, MY_IOCTL_CMD_IRQ2_DIS);

	close(s_motor);
	close(s_sw2);
	close(s_sw1);
}

int main(int argc, char *argv[])
{
	if(argc == 2) {
		if(strcmp(argv[1], "S") == 0) {
			pid_t pid_temp = fork();
	
			if(pid_temp == -1) {
				printf("error: %s (%d)\n", strerror(errno), __LINE__);
				return EXIT_FAILURE;
			}
			else if(pid_temp == 0) {
				main_setup_idle(); 
				exit(EXIT_SUCCESS); 
			}
			else {
				wait(NULL);
				printf("\n세팅과정 종료\n");
			}
		}
	}

	pthread_t thread_id_sw1, thread_id_buzzer, thread_id_led, thread_id_us1, thread_id_us2, thread_id_rapid;

	
	signal(SIGTERM, sig_handler);
	signal(SIGINT, sig_handler);

	main_init_open();
	main_init_welcome();

	pthread_create(&thread_id_us1, NULL, thread_func_us1, NULL);
	pthread_create(&thread_id_us2, NULL, thread_func_us2, NULL);
	pthread_create(&thread_id_sw1, NULL, thread_func_sw1, NULL);
	pthread_create(&thread_id_led, NULL, thread_func_led, NULL);
	pthread_create(&thread_id_buzzer, NULL, thread_func_buzzer, NULL);
	pthread_create(&thread_id_rapid, NULL, thread_func_rapid, NULL);

	pthread_join(thread_id_us1, NULL);
	pthread_join(thread_id_us2, NULL);
	pthread_join(thread_id_sw1, NULL);
	pthread_join(thread_id_led, NULL);
	pthread_join(thread_id_buzzer, NULL);
	pthread_join(thread_id_rapid, NULL);

	main_exit();

	return EXIT_SUCCESS;
}
