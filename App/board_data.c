#include "board_data.h"
#include <string.h>

typedef enum { INPUTS, OUTPUTS } BoardTopic;        // 定义板卡数据主题类型

/**
 * @brief 板卡数据节点
 * @param topic 数据主题
 * @param payload 数据负载指针
 * @param size 数据大小
 * @param next 指向下一个节点的指针
 */
typedef struct BoardDataNode {
    BoardTopic topic;
    void *payload;
    size_t size;
    const struct BoardDataNode *next;
} BoardDataNode;

static BoardInputs latest_inputs;
static BoardOutputs latest_outputs;

/**
 * @brief 定义板卡数据节点数组
 */
static const BoardDataNode nodes[] = {
    { INPUTS,  &latest_inputs,  sizeof latest_inputs,  &nodes[1] },
    { OUTPUTS, &latest_outputs, sizeof latest_outputs, NULL }
};

/**
 * @brief 查找指定主题的板卡数据节点
 * @param topic 数据主题
 * @return 指向找到的板卡数据节点的指针，如果未找到则返回NULL
 */
static const BoardDataNode *find_node(BoardTopic topic)
{
    for (const BoardDataNode *node = &nodes[0]; node != NULL; node = node->next) {
        if (node->topic == topic) return node;
    }
    return NULL;
}

/**
 * @brief 写入数据到板卡数据模块
 * @param topic 数据主题
 * @param sample 指向要写入的数据的指针,指向对象为BoardInputs或BoardOutputs结构体
 */
static void write_node(BoardTopic topic, const void *sample)
{
    const BoardDataNode *node = find_node(topic);
    if (node != NULL) memcpy(node->payload, sample, node->size);
}

/**
 * @brief 读取数据从板卡数据模块
 * @param topic 数据主题
 * @param snapshot 指向用于存储读取数据的缓冲区的指针
 */
static void read_node(BoardTopic topic, void *snapshot)
{
    const BoardDataNode *node = find_node(topic);
    if (node != NULL) memcpy(snapshot, node->payload, node->size);
}

/**
 * @brief 写入输入状态到板卡数据模块
 * @param sample 指向BoardInputs结构体的指针
 */
void BoardData_WriteInputs(const BoardInputs *sample)
{
    write_node(INPUTS, sample);
}

/**
 * @brief 读取输入状态从板卡数据模块
 * @return 返回最新的BoardInputs结构体快照
 */
BoardInputs BoardData_ReadInputs(void)
{
    BoardInputs snapshot = {0};
    read_node(INPUTS, &snapshot);
    return snapshot;
}

/**
 * @brief 发布输出状态到板卡数据模块
 * @param sample 指向BoardOutputs结构体的指针
 */
void BoardData_WriteOutputs(const BoardOutputs *sample)
{
    write_node(OUTPUTS, sample);
}

/**
 * @brief 读取输出状态从板卡数据模块
 * @return 返回最新的BoardOutputs结构体快照
 */
BoardOutputs BoardData_ReadOutputs(void)
{
    BoardOutputs snapshot = {0};
    read_node(OUTPUTS, &snapshot);
    return snapshot;
}
