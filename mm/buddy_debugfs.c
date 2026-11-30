#include <linux/mm.h>
#include <linux/printk.h>
#include <linux/slab.h>
#include <linux/kthread.h>
#include <linux/debugfs.h>
#include <linux/random.h>
#include <linux/delay.h>

/* For infinite loop test */
#define MAX_NR_LT_THREAD 32
#define MAX_NR_LT_CHUNKS 64

/* For single allocation test */
#define MAX_NR_SA_CHUNKS 32

struct chunk
{
	u8 *buf;
	u8 pat;
	u8 order;
};

static u32 order_to_size(u8 order)
{
	return (1 << order) * PAGE_SIZE;
}

static int fill_chunk(struct chunk *chunk, int tid)
{
	struct page *page;
	int nid = tid % 2;
	u8 order;
	u8 *buf;
	gfp_t flags = GFP_KERNEL | __GFP_NOWARN | __GFP_NORETRY;

	/*
	 * Thread 0 ~  3: 4KB ~ 4MB
	 * Thread 4 ~ 11: 4KB only
	 * Maximum = (4MB*24*4 + 4KB*24*12) = 384MB + 1536KB
	 */
	if ((tid >= 0) && (tid < (MAX_NR_LT_THREAD / 2))) {
		get_random_bytes(&order, sizeof(order));
		order %= 11;
	} else {
		order = 1;
	}

/*try_again:*/
	for (; order >= 0; order--) {
		page = alloc_pages_node(nid, flags, order);
		buf = page_address(page);
		if (buf)
			break;
	}

	if (buf) {
		u8 pat;

		get_random_bytes(&pat, sizeof(pat));
		memset(buf, pat, order_to_size(order));

		chunk->buf = buf;
		chunk->order = order;
		chunk->pat = pat;
	} else {
		goto has_error;
	}

	return 0;
has_error:
	chunk->buf = NULL;
	if (order == 0)
		return -1;
	return -2;
}

static int verify_chunk(struct chunk *chunk)
{
	if (chunk->buf) {
		u32 i;
		u32 size = order_to_size(chunk->order);
		u8 pat = chunk->pat;

		for (i = 0; i < size; i++) {
			if (chunk->buf[i] != pat)
				return -1;
		}
	}

	return 0;
}

static int clear_chunk(struct chunk *chunk)
{
	if (chunk->buf) {
		memset(chunk->buf, 0, order_to_size(chunk->order));
		free_pages((unsigned long)chunk->buf, chunk->order);
	}

	return 0;
}

/*
 * Infinite loop test for buddy allocator.
 * The test creates mulitiple kthread (MAX_NR_LT_THREAD), and each thread have
 * multiple memory chunks (MAX_NR_LT_CHUNKS).
 *
 * Test procedure:
 * 	1. Random order-sized page(s) are allocated from buddy allocator and
 * 	   assigned to every chunk.
 * 	   If there is no free pages avaiable, skip that chunk.
 * 	2. Fill random pattern onto the pages.
 * 	3. Verify the pattern.
 * 	4. Free those pages to buddy allocator.
 * 	5. Loop again.
 */
static int buddy_loop_test(void *data)
{
	int i, ret;
	struct chunk *chunks;
	u32 tid = *(u32*)data;
	u64 count = 0;

	chunks = kmalloc(MAX_NR_LT_CHUNKS * sizeof(*chunks), GFP_KERNEL);
	if (!chunks)
		goto has_error;

	while (!kthread_should_stop()) {
		for (i = 0; i < MAX_NR_LT_CHUNKS; i++) {
			ret = fill_chunk(&chunks[i], tid);
			if (ret == -1) {
				pr_err("loop_test[%u]: #%llu no mem\n",
					tid, count);
				break;
			} else if (ret < -1) {
				pr_err("loop_test[%u]: #%llu fill error\n",
					tid, count);
			}
		}
		for (i = 0; i < MAX_NR_LT_CHUNKS; i++) {
			ret = verify_chunk(&chunks[i]);
			if (ret)
				pr_err("loop_test[%u]: #%llu verify error\n",
					tid, count);
		}
		for (i = 0; i < MAX_NR_LT_CHUNKS; i++)
			clear_chunk(&chunks[i]);
		//pr_err("loop_test[%u]: #%llu end\n", tid, count++);
	}

	kfree(chunks);
	chunks = NULL;
	return 0;

has_error:
	kfree(chunks);
	chunks = NULL;
	pr_err("buddy_loop_test: end with errors\n");
	return -1;
}

static u32 lt_thread_id[MAX_NR_LT_THREAD];
static struct task_struct *lt_thread[MAX_NR_LT_THREAD];

static void buddy_start_test(void)
{
	int i;

	for (i = 0; i < MAX_NR_LT_THREAD; i++) {
		if (!lt_thread[i]) {
			lt_thread_id[i] = i;
			lt_thread[i] = kthread_run(buddy_loop_test, &lt_thread_id[i],
						"buddy_loop_test_%d", i);
		}
	}
}

static void buddy_stop_test(void)
{
	int i;

	for (i = 0; i < MAX_NR_LT_THREAD; i++) {
		if (lt_thread[i] != NULL) {
			kthread_stop(lt_thread[i]);
			lt_thread[i] = NULL;
		}
	}
}

static int buddy_cmd(void *data, u64 value)
{
	u32 cmd = (u32)value;

	if (cmd == 0) {
		buddy_stop_test();
	} else if (cmd == 1) {
		buddy_start_test();
	}

	return 0;
}

/* Single allocation test for buddy allocator */
static struct chunk sa_alloc_chunks[MAX_NR_SA_CHUNKS];

static int buddy_alloc(void *data, u64 value, int nid)
{
	static u64 count = 0;

	s64 _order = (s64)value;
	u8 order = abs(_order);
	gfp_t flags = GFP_KERNEL | __GFP_NOWARN | __GFP_NORETRY;
	u32 id = count % ARRAY_SIZE(sa_alloc_chunks);
	struct chunk *chunk = &sa_alloc_chunks[id];

	if (order < CONFIG_FORCE_MAX_ZONEORDER) {
		struct page *page;

		if (chunk->buf)
			free_pages((unsigned long)chunk->buf, chunk->order);

		page = alloc_pages_node(nid, flags, order);
		chunk->buf = (u8*) page_address(page);

		if (chunk->buf) {
			pr_err("chunks #%u order = %u\n", id, order);
			chunk->order = order;
			count++;
		}
	}

	return 0;
}

static int buddy_alloc0(void *data, u64 value)
{
	return buddy_alloc(data, value, 0);
}

static int buddy_alloc1(void *data, u64 value)
{
	return buddy_alloc(data, value, 1);
}

DEFINE_SIMPLE_ATTRIBUTE(buddy_cmd_fops, NULL, buddy_cmd, "%llu\n");
DEFINE_SIMPLE_ATTRIBUTE(buddy_alloc_fops0, NULL, buddy_alloc0, "%llu\n");
DEFINE_SIMPLE_ATTRIBUTE(buddy_alloc_fops1, NULL, buddy_alloc1, "%llu\n");

static int __init buddy_alloc_debugfs(void)
{
	struct dentry *dfs;

	memset(lt_thread_id, 0, sizeof(lt_thread_id));
	memset(lt_thread, 0, sizeof(lt_thread));
	memset(sa_alloc_chunks, 0, sizeof(sa_alloc_chunks));

	dfs = debugfs_create_dir("buddy_alloc", 0);
	if (!dfs) {
		pr_err("buddy: debugfs create dir failed\n");
		goto has_errors;
	}

	if (!debugfs_create_file("cmd", 0222, dfs, 0, &buddy_cmd_fops)) {
		pr_err("buddy: debugfs create cmd failed\n");
		goto has_errors;
	}

	if (!debugfs_create_file("order0", 0222, dfs, 0, &buddy_alloc_fops0)) {
		pr_err("buddy: debugfs create order0 failed\n");
		goto has_errors;
	}

	if (!debugfs_create_file("order1", 0222, dfs, 0, &buddy_alloc_fops1)) {
		pr_err("buddy: debugfs create order1 failed\n");
		goto has_errors;
	}

	return 0;
has_errors:
	return -1;
}
late_initcall(buddy_alloc_debugfs);
