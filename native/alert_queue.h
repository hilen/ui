#ifndef HILEN_UI_ALERT_QUEUE_H
#define HILEN_UI_ALERT_QUEUE_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct HlAlertRequest {
    struct HlAlertRequest *next;
    char *message;
    char *accept;
    char *cancel;
    char *group;
    int32_t flags;
    bool cancelled;
    void (*answer)(bool, void *);
    void *answer_context;
    void (*destroyed)(void *);
    void *owner;
} HlAlertRequest;

typedef HlAlertRequest HlAlertTicket;

typedef struct HlAlertQueue {
    HlAlertRequest *head;
    HlAlertRequest *tail;
    HlAlertRequest *shown;
} HlAlertQueue;

typedef HlAlertQueue *HlAlertQueueHandle;
typedef HlAlertRequest *HlAlertRequestHandle;

static _Thread_local HlAlertQueue *hl_active_alert_queue;

static inline HlAlertQueue *hl_alert_queue_new(void) {
    return calloc(1, sizeof(HlAlertQueue));
}

static inline void hl_alert_queue_activate(HlAlertQueue *queue) {
    hl_active_alert_queue = queue;
}

static inline void hl_alert_request_finish(HlAlertRequest *request, bool accepted) {
    if (request->answer) request->answer(accepted, request->answer_context);
    if (request->destroyed) request->destroyed(request->owner);
    free(request->message);
    free(request->accept);
    free(request->cancel);
    free(request->group);
    free(request);
}

static inline void hl_alert_queue_drop(HlAlertQueue *queue) {
    if (hl_active_alert_queue == queue) hl_active_alert_queue = NULL;
    if (queue->shown) hl_alert_request_finish(queue->shown, false);
    while (queue->head) {
        HlAlertRequest *request = queue->head;
        queue->head = request->next;
        hl_alert_request_finish(request, false);
    }
    free(queue);
}

static inline char *hl_alert_copy(const char *text) {
    size_t size = strlen(text) + 1;
    char *copy = malloc(size);
    return copy ? memcpy(copy, text, size) : NULL;
}

static inline HlAlertTicket *hl_alert_submit(const char *message, const char *accept, const char *cancel,
                                            const char *group, int32_t flags) {
    HlAlertQueue *queue = hl_active_alert_queue;
    if (!queue) return NULL;
    HlAlertRequest *request = calloc(1, sizeof *request);
    if (!request) return NULL;
    request->message = hl_alert_copy(message);
    request->accept = hl_alert_copy(accept);
    request->cancel = hl_alert_copy(cancel);
    request->group = hl_alert_copy(group);
    request->flags = flags;
    if (!request->message || !request->accept || !request->cancel || !request->group) {
        hl_alert_request_finish(request, false);
        return NULL;
    }
    if (queue->tail) queue->tail->next = request;
    else queue->head = request;
    queue->tail = request;
    return request;
}

static inline void hl_alert_watch(HlAlertTicket *request, void (*destroyed)(void *), void *owner) {
    request->destroyed = destroyed;
    request->owner = owner;
}

static inline void hl_alert_answer(HlAlertTicket *request, void (*answer)(bool, void *), void *context) {
    request->answer = answer;
    request->answer_context = context;
}

static inline void hl_alert_cancel_group(const char *group) {
    HlAlertQueue *queue = hl_active_alert_queue;
    if (!queue || !*group) return;
    if (queue->shown && !strcmp(queue->shown->group, group)) queue->shown->cancelled = true;
    for (HlAlertRequest *request = queue->head; request; request = request->next) {
        if (!strcmp(request->group, group)) request->cancelled = true;
    }
}

static inline bool hl_alert_queue_pending(HlAlertQueue *queue) {
    return queue->shown ? queue->shown->cancelled : queue->head != NULL;
}

static inline HlAlertRequest *hl_alert_queue_take(HlAlertQueue *queue) {
    if (queue->shown || !queue->head) return NULL;
    HlAlertRequest *request = queue->head;
    queue->head = request->next;
    if (!queue->head) queue->tail = NULL;
    queue->shown = request;
    return request;
}

static inline void hl_alert_queue_finish(HlAlertQueue *queue, bool accepted) {
    HlAlertRequest *request = queue->shown;
    if (!request) return;
    queue->shown = NULL;
    hl_alert_request_finish(request, accepted && !request->cancelled);
}

static inline bool hl_alert_cancelled(HlAlertRequest *request) { return request->cancelled; }
static inline int32_t hl_alert_flags(HlAlertRequest *request) { return request->flags; }
static inline const char *hl_alert_message(HlAlertRequest *request) { return request->message; }
static inline const char *hl_alert_accept_label(HlAlertRequest *request) { return request->accept; }
static inline const char *hl_alert_cancel_label(HlAlertRequest *request) { return request->cancel; }

#endif
