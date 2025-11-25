#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "binaryen-c.h"

#define VM_MAGIC 0x12721444
#define VM_MAGIC_VER2 0x12721445

/* clang-format off */

#define C1         1
#define C4         2
#define UNARY      4
#define BINARY     8
#define EXPRESSION 16
#define STATEMENT  32
#define UJUMP      64
#define CJUMP      128
#define RETURN     256

#define OPLIST( OP )                                                           \
	OP( UNDEF,      ( 0                        ) )                             \
	OP( IGNORE,     ( 0                        ) )                             \
	OP( BREAK,      (               STATEMENT  ) )                             \
	OP( ENTER,      ( C4 |          STATEMENT  ) )                             \
	OP( LEAVE,      ( C4 | UNARY  | RETURN     ) )                             \
	OP( CALL,       (      UNARY  | EXPRESSION ) )                             \
	OP( PUSH,       (               EXPRESSION ) )                             \
	OP( POP,        (      UNARY  | STATEMENT  ) )                             \
	OP( CONST,      ( C4 |          EXPRESSION ) )                             \
	OP( LOCAL,      ( C4 |          EXPRESSION ) )                             \
	OP( JUMP,       (      UNARY  | UJUMP      ) )                             \
	OP( EQ,         ( C4 | BINARY | CJUMP      ) )                             \
	OP( NE,         ( C4 | BINARY | CJUMP      ) )                             \
	OP( LTI,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( LEI,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( GTI,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( GEI,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( LTU,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( LEU,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( GTU,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( GEU,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( EQF,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( NEF,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( LTF,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( LEF,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( GTF,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( GEF,        ( C4 | BINARY | CJUMP      ) )                             \
	OP( LOAD1,      (      UNARY  | EXPRESSION ) )                             \
	OP( LOAD2,      (      UNARY  | EXPRESSION ) )                             \
	OP( LOAD4,      (      UNARY  | EXPRESSION ) )                             \
	OP( STORE1,     (      BINARY | STATEMENT  ) )                             \
	OP( STORE2,     (      BINARY | STATEMENT  ) )                             \
	OP( STORE4,     (      BINARY | STATEMENT  ) )                             \
	OP( ARG,        ( C1 | UNARY  | STATEMENT  ) )                             \
	OP( BLOCK_COPY, ( C4 | BINARY | STATEMENT  ) )                             \
	OP( SEX8,       (      UNARY  | EXPRESSION ) )                             \
	OP( SEX16,      (      UNARY  | EXPRESSION ) )                             \
	OP( NEGI,       (      UNARY  | EXPRESSION ) )                             \
	OP( ADD,        (      BINARY | EXPRESSION ) )                             \
	OP( SUB,        (      BINARY | EXPRESSION ) )                             \
	OP( DIVI,       (      BINARY | EXPRESSION ) )                             \
	OP( DIVU,       (      BINARY | EXPRESSION ) )                             \
	OP( MODI,       (      BINARY | EXPRESSION ) )                             \
	OP( MODU,       (      BINARY | EXPRESSION ) )                             \
	OP( MULI,       (      BINARY | EXPRESSION ) )                             \
	OP( MULU,       (      BINARY | EXPRESSION ) )                             \
	OP( BAND,       (      BINARY | EXPRESSION ) )                             \
	OP( BOR,        (      BINARY | EXPRESSION ) )                             \
	OP( BXOR,       (      BINARY | EXPRESSION ) )                             \
	OP( BCOM,       (      UNARY  | EXPRESSION ) )                             \
	OP( LSH,        (      BINARY | EXPRESSION ) )                             \
	OP( RSHI,       (      BINARY | EXPRESSION ) )                             \
	OP( RSHU,       (      BINARY | EXPRESSION ) )                             \
	OP( NEGF,       (      UNARY  | EXPRESSION ) )                             \
	OP( ADDF,       (      BINARY | EXPRESSION ) )                             \
	OP( SUBF,       (      BINARY | EXPRESSION ) )                             \
	OP( DIVF,       (      BINARY | EXPRESSION ) )                             \
	OP( MULF,       (      BINARY | EXPRESSION ) )                             \
	OP( CVIF,       (      UNARY  | EXPRESSION ) )                             \
	OP( CVFI,       (      UNARY  | EXPRESSION ) )

/* clang-format on */

typedef enum {
#define OP( x, c ) OP_##x,
	OPLIST( OP )
#undef OP
} opcode_t;

const char *opnames[] = {
#define OP( x, c ) #x,
	OPLIST( OP )
#undef OP
};

typedef struct {
	int vmMagic;

	int instructionCount;

	int codeOffset;
	int codeLength;

	int dataOffset;
	int dataLength;
	int litLength;
	int bssLength;

	// below here is version 2
	int jtrgLength; // number of jump table targets
} vmHeader_t;

#define ARRAY_SIZE( x ) (int)( sizeof( x ) / sizeof( x[0] ) )

#define MAX_FUNCTION_ARGS 48
#define MAX_VMMAIN_ARGS 14
#define MAX_SYSCALL_ARGS 16
#define MAX_SYSCALLS 1024

struct vmBlock_s;
struct vmExpr_s;

typedef struct vmJumpTable_s {
	struct vmExpr_s *lowerGuard;
	struct vmExpr_s *lowerIndex;
	struct vmExpr_s *lowerBound;

	struct vmExpr_s *upperGuard;
	struct vmExpr_s *upperIndex;
	struct vmExpr_s *upperBound;

	struct vmBlock_s **targets;
	int numTargets;

	struct vmBlock_s *defaultTarget;
} vmJumpTable_t;

typedef struct vmExpr_s {
	struct {
		int instruction : 24;
		int op : 8;
	};
	int constant;

	struct vmExpr_s *left;
	struct vmExpr_s *right;

	/* iterator used by basic blocks */
	struct vmExpr_s *prev;
	struct vmExpr_s *next;
} vmExpr_t;

typedef struct vmBlock_s {
	int instruction;

	vmExpr_t instrs;
	struct vmBlock_s *target;
	vmJumpTable_t *table;

	/* iterator used by functions */
	struct vmBlock_s *prev;
	struct vmBlock_s *next;

	/* wasm state */
	BinaryenExpressionRef jumpIndex;
	BinaryenExpressionRef jumpCond;
	BinaryenExpressionRef body;
	RelooperBlockRef reloop;
} vmBlock_t;

typedef struct {
	int instruction;
	int frameSize;
	int numParams;
	int numValues;
	int needParamsStack;
	int needValuesStack;

	vmBlock_t blocks;
} vmFunction_t;

typedef struct vmContext_s {
	/* source information */
	const vmHeader_t *header;
	const uint8_t *code;
	const uint8_t *data;

	/* allocation pools */
	vmFunction_t *functionPool;
	int maxFunctions;
	int nextFunction;

	vmBlock_t *blockPool;
	int maxBlocks;
	int nextBlock;

	vmExpr_t *exprPool;
	int maxExprs;
	int nextExpr;

	vmJumpTable_t *tablePool;
	int maxTables;
	int nextTable;

	vmBlock_t **tableTargets;
	int maxTableTargets;
	int nextTableTarget;

	BinaryenIndex *tableIndices;
	int maxTableIndices;

	/* wasm state */
	BinaryenModuleRef module;

	BinaryenType paramsTypes[MAX_FUNCTION_ARGS];

	BinaryenExpressionRef pendingArgs[MAX_FUNCTION_ARGS];
	int numPendingArgs;

	BinaryenExpressionRef pendingInstrs[4096];
	int numPendingInstrs;
} vmContext_t;

static int VM_Constant4( const uint8_t *buffer, int pc ) {
	int v = 0;

	v |= (unsigned int)buffer[pc + 0] << 0;
	v |= (unsigned int)buffer[pc + 1] << 8;
	v |= (unsigned int)buffer[pc + 2] << 16;
	v |= (unsigned int)buffer[pc + 3] << 24;

	return v;
}

static int VM_Constant1( const uint8_t *buffer, int pc ) {
	return (int)buffer[pc];
}

static int VM_IsReturn( int op ) {
	switch ( op ) {
#define OP( x, flags )                                                                                                                     \
	case OP_##x:                                                                                                                           \
		return ( flags & RETURN ) == RETURN;
		OPLIST( OP )
#undef OP
	}

	return 0;
}

static int VM_IsConditionalJump( int op ) {
	switch ( op ) {
#define OP( x, flags )                                                                                                                     \
	case OP_##x:                                                                                                                           \
		return ( flags & CJUMP ) == CJUMP;
		OPLIST( OP )
#undef OP
	}

	return 0;
}

static int VM_IsUnconditionalJump( int op ) {
	switch ( op ) {
#define OP( x, flags )                                                                                                                     \
	case OP_##x:                                                                                                                           \
		return ( flags & UJUMP ) == UJUMP;
		OPLIST( OP )
#undef OP
	}

	return 0;
}

static int VM_IsStatement( int op ) {
	switch ( op ) {
#define OP( x, flags )                                                                                                                     \
	case OP_##x:                                                                                                                           \
		return ( flags & ( STATEMENT | UJUMP | CJUMP | RETURN ) ) != 0;
		OPLIST( OP )
#undef OP
	}

	return 0;
}

static int VM_ProducesResult( int op ) {
	switch ( op ) {
#define OP( x, flags )                                                                                                                     \
	case OP_##x:                                                                                                                           \
		return ( flags & EXPRESSION ) == EXPRESSION;
		OPLIST( OP )
#undef OP
	}

	return 0;
}

static int VM_IsUnary( int op ) {
	switch ( op ) {
#define OP( x, flags )                                                                                                                     \
	case OP_##x:                                                                                                                           \
		return ( flags & UNARY ) == UNARY;
		OPLIST( OP )
#undef OP
	}

	return 0;
}

static int VM_IsBinary( int op ) {
	switch ( op ) {
#define OP( x, flags )                                                                                                                     \
	case OP_##x:                                                                                                                           \
		return ( flags & BINARY ) == BINARY;
		OPLIST( OP )
#undef OP
	}

	return 0;
}

static int VM_HasConstant4( int op ) {
	switch ( op ) {
#define OP( x, flags )                                                                                                                     \
	case OP_##x:                                                                                                                           \
		return ( flags & C4 ) == C4;
		OPLIST( OP )
#undef OP
	}

	return 0;
}

static int VM_HasConstant1( int op ) {
	switch ( op ) {
#define OP( x, flags )                                                                                                                     \
	case OP_##x:                                                                                                                           \
		return ( flags & C1 ) == C1;
		OPLIST( OP )
#undef OP
	}

	return 0;
}

static int VM_LocalValueIndex( int frameSize, int offset ) {
	if ( offset >= frameSize ) {
		return -1;
	}

	/* flipped, need to know total number of params or values to correct */
	return ( frameSize - offset - 4 ) >> 2;
}

static int VM_LocalParamIndex( int frameSize, int offset ) {
	if ( offset < ( 8 + frameSize ) ) {
		return -1;
	}

	return ( offset - frameSize - 8 ) >> 2;
}

/* -- linked lists ---------------------------------------------------------- */

#define LIST_FOR_EACH( type, list, it )                                                                                                    \
	for ( type *it = list.next, *it##Next = it->next; it != ( &list ); it = it##Next, it##Next = it->next )

#define LIST_IS_EMPTY( list ) list.next == ( &list )

#define LIST_HAS_NEXT( list, n ) ( n )->next != ( &list )

#define LIST_INIT( list )                                                                                                                  \
	do {                                                                                                                                   \
		list.next = list.prev = &list;                                                                                                     \
	} while ( 0 )

#define LIST_INSERT_AFTER( list, after, n )                                                                                                \
	do {                                                                                                                                   \
		(void)list;                                                                                                                        \
		( n )->prev = ( after );                                                                                                           \
		( n )->next = ( after )->next;                                                                                                     \
		( n )->next->prev = ( n );                                                                                                         \
		( n )->prev->next = ( n );                                                                                                         \
	} while ( 0 )

#define LIST_APPEND( list, n ) LIST_INSERT_AFTER( list, list.prev, n )

#define LIST_REMOVE( list, n )                                                                                                             \
	do {                                                                                                                                   \
		(void)list;                                                                                                                        \
		( n )->prev->next = ( n )->next;                                                                                                   \
		( n )->next->prev = ( n )->prev;                                                                                                   \
	} while ( 0 )

/* -- wasm code generation -------------------------------------------------- */

static void VM_WASM_AppendInstruction( vmContext_t *ctx, BinaryenExpressionRef expr ) {
	assert( ctx->numPendingInstrs < ARRAY_SIZE( ctx->pendingInstrs ) );

	ctx->pendingInstrs[ctx->numPendingInstrs++] = expr;
}

static BinaryenExpressionRef VM_WASM_ReinterpretFloat32( vmContext_t *ctx, BinaryenExpressionRef value ) {
	if ( BinaryenExpressionGetType( value ) == BinaryenTypeInt32() ) {
		return value;
	}

	return BinaryenUnary( ctx->module, BinaryenReinterpretFloat32(), value );
}

static BinaryenExpressionRef VM_WASM_ReinterpretInt32( vmContext_t *ctx, BinaryenExpressionRef value ) {
	if ( BinaryenExpressionGetType( value ) == BinaryenTypeFloat32() ) {
		return value;
	}

	return BinaryenUnary( ctx->module, BinaryenReinterpretInt32(), value );
}

static BinaryenExpressionRef VM_WASM_Constant( vmContext_t *ctx, int value ) {
	return BinaryenConst( ctx->module, BinaryenLiteralInt32( value ) );
}

static BinaryenExpressionRef VM_WASM_StackAddress( vmContext_t *ctx, int offset ) {
	BinaryenExpressionRef sp = BinaryenLocalGet( ctx->module, 0, BinaryenTypeInt32() );
	return BinaryenBinary( ctx->module, BinaryenAddInt32(), sp, VM_WASM_Constant( ctx, offset ) );
}

static void VM_WASM_Store( vmContext_t *ctx, int op, BinaryenExpressionRef addr, BinaryenExpressionRef value ) {
	BinaryenExpressionRef params[2] = { NULL };
	BinaryenExpressionRef store = NULL;

	if ( BinaryenExpressionGetType( value ) == BinaryenTypeFloat32() ) {
		value = VM_WASM_ReinterpretFloat32( ctx, value );
	}

	/* handle references to local values */
	if ( BinaryenExpressionGetId( addr ) == BinaryenConstId() ) {
		int index = BinaryenConstGetValueI32( addr );

		if ( index < 0 ) {
			index = -index;

			VM_WASM_AppendInstruction( ctx, BinaryenLocalSet( ctx->module, index, value ) );

			return;
		}
	}

	params[0] = addr;
	params[1] = value;

	switch ( op ) {
		case OP_STORE1:
			store = BinaryenCall( ctx->module, "store1", params, ARRAY_SIZE( params ), BinaryenTypeNone() );
			break;
		case OP_STORE2:
			store = BinaryenCall( ctx->module, "store2", params, ARRAY_SIZE( params ), BinaryenTypeNone() );
			break;
		case OP_STORE4:
			store = BinaryenCall( ctx->module, "store4", params, ARRAY_SIZE( params ), BinaryenTypeNone() );
			break;
	}

	VM_WASM_AppendInstruction( ctx, store );
}

static BinaryenExpressionRef VM_WASM_Load( vmContext_t *ctx, int op, BinaryenExpressionRef addr ) {
	BinaryenExpressionRef load = NULL;

	/* handle references to local values */
	if ( BinaryenExpressionGetId( addr ) == BinaryenConstId() ) {
		int index = BinaryenConstGetValueI32( addr );

		if ( index < 0 ) {
			index = -index;

			return BinaryenLocalGet( ctx->module, index, BinaryenTypeInt32() );
		}
	}

	switch ( op ) {
		case OP_LOAD1:
			load = BinaryenCall( ctx->module, "load1", &addr, 1, BinaryenTypeInt32() );
			break;
		case OP_LOAD2:
			load = BinaryenCall( ctx->module, "load2", &addr, 1, BinaryenTypeInt32() );
			break;
		case OP_LOAD4:
			load = BinaryenCall( ctx->module, "load4", &addr, 1, BinaryenTypeInt32() );
			break;
	}

	return load;
}

static BinaryenExpressionRef VM_WASM_EmitExpression( vmContext_t *ctx, vmFunction_t *fn, vmExpr_t *expr ) {
	BinaryenExpressionRef left = NULL;
	BinaryenExpressionRef right = NULL;
	int paramIndex;
	int valueIndex;

	if ( expr->left ) {
		if ( !( left = VM_WASM_EmitExpression( ctx, fn, expr->left ) ) ) {
			return NULL;
		}
	}

	if ( expr->right ) {
		if ( !( right = VM_WASM_EmitExpression( ctx, fn, expr->right ) ) ) {
			return NULL;
		}
	}

	switch ( expr->op ) {
		case OP_CALL: {
			BinaryenExpressionRef params[MAX_FUNCTION_ARGS];
			BinaryenExpressionRef call;
			vmFunction_t *target;
			int id;

			target = NULL;
			id = 0;

			if ( BinaryenExpressionGetId( left ) == BinaryenConstId() ) {
				int value = BinaryenConstGetValueI32( left );

				if ( value >= 0 ) {
					for ( int i = 0; i < ctx->nextFunction; i++ ) {
						vmFunction_t *fn = &ctx->functionPool[i];

						if ( fn->instruction == value ) {
							target = fn;
							break;
						}
					}
				} else {
					id = value;
				}
			}

			if ( target ) {
				char name[16];

				snprintf( name, sizeof( name ), "fn%x", target->instruction );

				if ( target->needParamsStack ) {
					params[0] = BinaryenLocalGet( ctx->module, 0, BinaryenTypeInt32() );

					for ( int i = 0; i < ctx->numPendingArgs; i++ ) {
						VM_WASM_Store( ctx, OP_STORE4, VM_WASM_StackAddress( ctx, 8 + i * 4 ), ctx->pendingArgs[i] );
					}

					call = BinaryenCall( ctx->module, name, params, 1, BinaryenTypeInt32() );
				} else {
					params[0] = BinaryenLocalGet( ctx->module, 0, BinaryenTypeInt32() );

					for ( int i = 0; i < ctx->numPendingArgs; i++ ) {
						params[1 + i] = ctx->pendingArgs[i];
					}

					assert( target->numParams <= ctx->numPendingArgs );

					call = BinaryenCall( ctx->module, name, params, 1 + target->numParams, BinaryenTypeInt32() );
				}
			} else {
				/* pass stack pointer / id, the other args will be filled from the emulated stack */
				params[0] = BinaryenLocalGet( ctx->module, 0, BinaryenTypeInt32() );
				params[1] = left;

				for ( int i = 0; i < ctx->numPendingArgs; i++ ) {
					VM_WASM_Store( ctx, OP_STORE4, VM_WASM_StackAddress( ctx, 8 + i * 4 ), ctx->pendingArgs[i] );
				}

				if ( id ) {
					call = BinaryenCall( ctx->module, "syscall", params, 2, BinaryenTypeInt32() );
				} else {
					BinaryenExpressionRef address = BinaryenExpressionCopy( left, ctx->module );
					BinaryenExpressionRef index =
						BinaryenBinary( ctx->module, BinaryenAddInt32(), address, VM_WASM_Constant( ctx, MAX_SYSCALLS ) );
					call = BinaryenCallIndirect( ctx->module, "0", index, params, 2, ctx->paramsTypes[2], BinaryenTypeInt32() );
				}
			}

			ctx->numPendingArgs = 0;

			return call;
		}

		case OP_PUSH:
			return VM_WASM_Constant( ctx, 0 );

		case OP_CONST:
			return VM_WASM_Constant( ctx, expr->constant );

		case OP_LOCAL:
			if ( !fn->needParamsStack ) {
				paramIndex = VM_LocalParamIndex( fn->frameSize, expr->constant );

				if ( paramIndex >= 0 ) {
					/* skip stack pointer */
					paramIndex += 1;

					/* negate so VM_WASM_Load / VM_WASM_Store know this is a local index */
					paramIndex = -paramIndex;

					return VM_WASM_Constant( ctx, paramIndex );
				}
			}

			if ( !fn->needValuesStack ) {
				valueIndex = VM_LocalValueIndex( fn->frameSize, expr->constant );

				if ( valueIndex >= 0 ) {
					/* skip stack pointer and params */
					valueIndex += 1 + fn->numParams;

					/* negate so VM_WASM_Load / VM_WASM_Store know this is a local index */
					valueIndex = -valueIndex;

					return VM_WASM_Constant( ctx, valueIndex );
				}
			}

			return VM_WASM_StackAddress( ctx, expr->constant );

		case OP_LOAD1:
		case OP_LOAD2:
		case OP_LOAD4:
			return VM_WASM_Load( ctx, expr->op, left );

		case OP_SEX8:
			return BinaryenUnary( ctx->module, BinaryenExtendS8Int32(), left );

		case OP_SEX16:
			return BinaryenUnary( ctx->module, BinaryenExtendS16Int32(), left );

		case OP_NEGI:
			return BinaryenBinary( ctx->module, BinaryenSubInt32(), VM_WASM_Constant( ctx, 0 ), left );

		case OP_ADD:
			return BinaryenBinary( ctx->module, BinaryenAddInt32(), left, right );

		case OP_SUB:
			return BinaryenBinary( ctx->module, BinaryenSubInt32(), left, right );

		case OP_DIVI:
			return BinaryenBinary( ctx->module, BinaryenDivSInt32(), left, right );

		case OP_DIVU:
			return BinaryenBinary( ctx->module, BinaryenDivUInt32(), left, right );

		case OP_MODI:
			return BinaryenBinary( ctx->module, BinaryenRemSInt32(), left, right );

		case OP_MODU:
			return BinaryenBinary( ctx->module, BinaryenRemUInt32(), left, right );

		case OP_MULI:
			return BinaryenBinary( ctx->module, BinaryenMulInt32(), left, right );

		case OP_MULU:
			return BinaryenBinary( ctx->module, BinaryenMulInt32(), left, right );

		case OP_BAND:
			return BinaryenBinary( ctx->module, BinaryenAndInt32(), left, right );

		case OP_BOR:
			return BinaryenBinary( ctx->module, BinaryenOrInt32(), left, right );

		case OP_BXOR:
			return BinaryenBinary( ctx->module, BinaryenXorInt32(), left, right );

		case OP_BCOM:
			return BinaryenBinary( ctx->module, BinaryenXorInt32(), left, VM_WASM_Constant( ctx, -1 ) );

		case OP_LSH:
			return BinaryenBinary( ctx->module, BinaryenShlInt32(), left, right );

		case OP_RSHI:
			return BinaryenBinary( ctx->module, BinaryenShrSInt32(), left, right );

		case OP_RSHU:
			return BinaryenBinary( ctx->module, BinaryenShrUInt32(), left, right );

		case OP_NEGF:
			left = VM_WASM_ReinterpretInt32( ctx, left );
			return BinaryenUnary( ctx->module, BinaryenNegFloat32(), left );

		case OP_ADDF:
			left = VM_WASM_ReinterpretInt32( ctx, left );
			right = VM_WASM_ReinterpretInt32( ctx, right );
			return BinaryenBinary( ctx->module, BinaryenAddFloat32(), left, right );

		case OP_SUBF:
			left = VM_WASM_ReinterpretInt32( ctx, left );
			right = VM_WASM_ReinterpretInt32( ctx, right );
			return BinaryenBinary( ctx->module, BinaryenSubFloat32(), left, right );

		case OP_DIVF:
			left = VM_WASM_ReinterpretInt32( ctx, left );
			right = VM_WASM_ReinterpretInt32( ctx, right );
			return BinaryenBinary( ctx->module, BinaryenDivFloat32(), left, right );

		case OP_MULF:
			left = VM_WASM_ReinterpretInt32( ctx, left );
			right = VM_WASM_ReinterpretInt32( ctx, right );
			return BinaryenBinary( ctx->module, BinaryenMulFloat32(), left, right );

		case OP_CVIF:
			return BinaryenUnary( ctx->module, BinaryenConvertSInt32ToFloat32(), left );

		case OP_CVFI:
			left = VM_WASM_ReinterpretInt32( ctx, left );
			return BinaryenUnary( ctx->module, BinaryenTruncSatSFloat32ToInt32(), left );

		default:
			fprintf( stderr, "Unhandled op %d when emitting expression\n", expr->op );
			return NULL;
	}
}

static int VM_WASM_EmitBlock( vmContext_t *ctx, vmFunction_t *fn, vmBlock_t *block ) {
	char name[16];

	/* reset state */
	ctx->numPendingArgs = 0;
	ctx->numPendingInstrs = 0;

	LIST_FOR_EACH( vmExpr_t, block->instrs, instr ) {
		BinaryenExpressionRef left = NULL;
		BinaryenExpressionRef right = NULL;

		if ( instr->left ) {
			if ( !( left = VM_WASM_EmitExpression( ctx, fn, instr->left ) ) ) {
				return 0;
			}
		}

		if ( instr->right ) {
			if ( !( right = VM_WASM_EmitExpression( ctx, fn, instr->right ) ) ) {
				return 0;
			}
		}

		switch ( instr->op ) {
			case OP_ENTER: {
				int frameSize = instr->constant;

				/* push stack frame */
				BinaryenExpressionRef oldSP = BinaryenLocalGet( ctx->module, 0, BinaryenTypeInt32() );
				BinaryenExpressionRef newSP = BinaryenBinary( ctx->module, BinaryenSubInt32(), oldSP, VM_WASM_Constant( ctx, frameSize ) );
				VM_WASM_AppendInstruction( ctx, BinaryenLocalSet( ctx->module, 0, newSP ) );
			} break;

			case OP_LEAVE: {
				left = VM_WASM_ReinterpretFloat32( ctx, left );

				/* return from function */
				VM_WASM_AppendInstruction( ctx, BinaryenReturn( ctx->module, left ) );
			} break;

			case OP_POP:
				VM_WASM_AppendInstruction( ctx, BinaryenDrop( ctx->module, left ) );
				break;

			case OP_BREAK:
				VM_WASM_AppendInstruction( ctx, BinaryenUnreachable( ctx->module ) );
				break;

			case OP_STORE1:
			case OP_STORE2:
			case OP_STORE4:
				VM_WASM_Store( ctx, instr->op, left, right );
				break;

			case OP_ARG: {
				int index = ( instr->constant - 8 ) / 4;

				if ( index >= ARRAY_SIZE( ctx->pendingArgs ) ) {
					fprintf( stderr, "Overflowed arguments buffer\n" );
					return 0;
				}

				ctx->pendingArgs[index] = VM_WASM_ReinterpretFloat32( ctx, left );

				if ( index >= ctx->numPendingArgs ) {
					ctx->numPendingArgs = index + 1;
				}
			} break;

			case OP_BLOCK_COPY: {
				BinaryenExpressionRef params[] = { left, right, VM_WASM_Constant( ctx, instr->constant ) };
				BinaryenExpressionRef copy = BinaryenCall( ctx->module, "blockcopy", params, ARRAY_SIZE( params ), BinaryenTypeNone() );
				VM_WASM_AppendInstruction( ctx, copy );
			} break;

			case OP_JUMP: {
				BinaryenExpressionRef addr = left;

				if ( BinaryenExpressionGetId( addr ) != BinaryenConstId() ) {
					block->jumpIndex = addr;
				}
			} break;

			case OP_EQ:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenEqInt32(), left, right );
				break;

			case OP_NE:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenNeInt32(), left, right );
				break;

			case OP_LTI:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenLtSInt32(), left, right );
				break;

			case OP_LEI:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenLeSInt32(), left, right );
				break;

			case OP_GTI:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenGtSInt32(), left, right );
				break;

			case OP_GEI:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenGeSInt32(), left, right );
				break;

			case OP_LTU:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenLtUInt32(), left, right );
				break;

			case OP_LEU:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenLeUInt32(), left, right );
				break;

			case OP_GTU:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenGtUInt32(), left, right );
				break;

			case OP_GEU:
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenGeUInt32(), left, right );
				break;

			case OP_EQF:
				left = VM_WASM_ReinterpretInt32( ctx, left );
				right = VM_WASM_ReinterpretInt32( ctx, right );
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenEqFloat32(), left, right );
				break;

			case OP_NEF:
				left = VM_WASM_ReinterpretInt32( ctx, left );
				right = VM_WASM_ReinterpretInt32( ctx, right );
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenNeFloat32(), left, right );
				break;

			case OP_LTF:
				left = VM_WASM_ReinterpretInt32( ctx, left );
				right = VM_WASM_ReinterpretInt32( ctx, right );
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenLtFloat32(), left, right );
				break;

			case OP_LEF:
				left = VM_WASM_ReinterpretInt32( ctx, left );
				right = VM_WASM_ReinterpretInt32( ctx, right );
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenLeFloat32(), left, right );
				break;

			case OP_GTF:
				left = VM_WASM_ReinterpretInt32( ctx, left );
				right = VM_WASM_ReinterpretInt32( ctx, right );
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenGtFloat32(), left, right );
				break;

			case OP_GEF:
				left = VM_WASM_ReinterpretInt32( ctx, left );
				right = VM_WASM_ReinterpretInt32( ctx, right );
				block->jumpCond = BinaryenBinary( ctx->module, BinaryenGeFloat32(), left, right );
				break;
		}
	}

	snprintf( name, sizeof( name ), "blk%x", block->instruction );

	block->body = BinaryenBlock( ctx->module, name, ctx->pendingInstrs, ctx->numPendingInstrs, BinaryenTypeNone() );

	return 1;
}

static int VM_WASM_EmitFunction( vmContext_t *ctx, vmFunction_t *fn ) {
	BinaryenExpressionRef relooped;
	char name[16];

	snprintf( name, sizeof( name ), "fn%x", fn->instruction );

	/* emit initial blocks */
	LIST_FOR_EACH( vmBlock_t, fn->blocks, block ) {
		if ( !VM_WASM_EmitBlock( ctx, fn, block ) ) {
			return 0;
		}
	}

	/* run blocks through relooper to get the function body */
	{
		RelooperRef relooper = RelooperCreate( ctx->module );
		RelooperBlockRef unreachableBlock = NULL;

		LIST_FOR_EACH( vmBlock_t, fn->blocks, block ) {
			if ( block->table ) {
				block->reloop = RelooperAddBlockWithSwitch( relooper, block->body, block->jumpIndex );

				if ( !block->table->defaultTarget && !unreachableBlock ) {
					BinaryenExpressionRef instr = BinaryenUnreachable( ctx->module );
					BinaryenExpressionRef body = BinaryenBlock( ctx->module, "unreachable", &instr, 1, BinaryenTypeNone() );
					unreachableBlock = RelooperAddBlock( relooper, body );
				}
			} else {
				block->reloop = RelooperAddBlock( relooper, block->body );
			}
		}

		LIST_FOR_EACH( vmBlock_t, fn->blocks, block ) {
			vmExpr_t *tail = block->instrs.prev;

			if ( VM_IsConditionalJump( tail->op ) ) {
				/* conditional, direct jump */
				if ( block->target == block->next ) {
					RelooperAddBranch( block->reloop, block->next->reloop, NULL, NULL );
				} else {
					RelooperAddBranch( block->reloop, block->target->reloop, block->jumpCond, NULL );
					RelooperAddBranch( block->reloop, block->next->reloop, NULL, NULL );
				}
			} else if ( VM_IsUnconditionalJump( tail->op ) ) {
				if ( block->table ) {
					/* unconditional, indirect jump */
					int lastTarget = -1;
					int added = 0;

					/* group all indices that map to the same target */
					while ( added < block->table->numTargets ) {
						int numTableIndices = 0;
						vmBlock_t *next = NULL;

						for ( int i = 0; i < block->table->numTargets; i++ ) {
							vmBlock_t *it = block->table->targets[i];

							if ( it->instruction > lastTarget && ( next == NULL || it->instruction < next->instruction ) ) {
								next = it;
							}
						}

						if ( !next ) {
							fprintf( stderr, "Failed to group targets for jump table\n" );
							return 0;
						}

						for ( int i = 0; i < block->table->numTargets; i++ ) {
							vmBlock_t *it = block->table->targets[i];

							if ( it == next ) {
								if ( numTableIndices >= ctx->maxTableIndices ) {
									fprintf( stderr, "Overflowed indices buffer\n" );
									return 0;
								}

								ctx->tableIndices[numTableIndices++] = i;
							}
						}

						if ( next != block->table->defaultTarget ) {
							RelooperAddBranchForSwitch( block->reloop, next->reloop, ctx->tableIndices, numTableIndices, NULL );
						}

						lastTarget = next->instruction;
						added += numTableIndices;
					}

					/* always emit a default */
					if ( block->table->defaultTarget ) {
						vmBlock_t *defaultBlock = block->table->defaultTarget;
						RelooperAddBranchForSwitch( block->reloop, defaultBlock->reloop, NULL, 0, NULL );
					} else {
						RelooperAddBranchForSwitch( block->reloop, unreachableBlock, NULL, 0, NULL );
					}
				} else {
					/* unconditional, direct jump */
					RelooperAddBranch( block->reloop, block->target->reloop, NULL, NULL );
				}
			} else if ( !VM_IsReturn( tail->op ) ) {
				/* fallthrough */
				if ( LIST_HAS_NEXT( fn->blocks, block ) ) {
					RelooperAddBranch( block->reloop, block->next->reloop, NULL, NULL );
				}
			}
		}

		relooped = RelooperRenderAndDispose( relooper, fn->blocks.next->reloop, 0 );
	}

	/* add to module */
	{
		BinaryenType paramsType = ctx->paramsTypes[1 + fn->numParams];
		BinaryenType *valueTypes = alloca( fn->numValues * sizeof( BinaryenType ) );

		for ( int i = 0; i < fn->numValues; i++ ) {
			valueTypes[i] = BinaryenTypeInt32();
		}

		BinaryenAddFunction( ctx->module, name, paramsType, BinaryenTypeInt32(), valueTypes, fn->numValues, relooped );
	}

	/* add to indirect call table */
	{
		const char *names[1];
		char segment[32];
		char adapter[32];
		int index;

		/* add adapter to the indirect call table */
		snprintf( segment, sizeof( segment ), "%s-adapter", name );
		snprintf( adapter, sizeof( adapter ), "indirect%d", fn->numParams );
		names[0] = adapter;

		index = MAX_SYSCALLS + fn->instruction;

		BinaryenAddActiveElementSegment( ctx->module, "0", segment, names, 1, VM_WASM_Constant( ctx, index ) );

		/* add actual function to the indirect call table */
		snprintf( segment, sizeof( segment ), "%s-pointer", name );
		names[0] = name;

		index += ctx->header->instructionCount;

		BinaryenAddActiveElementSegment( ctx->module, "0", segment, names, 1, VM_WASM_Constant( ctx, index ) );
	}

	return 1;
}

static void VM_WASM_EmitVmMain( vmContext_t *ctx, vmFunction_t *entryPoint ) {
	BinaryenExpressionRef params[2];
	BinaryenExpressionRef call;
	char name[32];

	snprintf(name, sizeof(name), "indirect%d", entryPoint->numParams);

	params[0] = BinaryenLocalGet( ctx->module, 0, BinaryenTypeInt32() );
	params[1] = VM_WASM_Constant( ctx, 0 ); /* vmMain table entry */
	call = BinaryenCall( ctx->module, name, params, ARRAY_SIZE(params), BinaryenTypeInt32() );

	BinaryenAddFunction( ctx->module, "vmMain", BinaryenTypeInt32(), BinaryenTypeInt32(), NULL, 0, call );
}

static int VM_WASM_CompileModule( vmContext_t *ctx ) {
	VM_WASM_EmitVmMain( ctx, &ctx->functionPool[0] );

	for ( int i = 0; i < ctx->nextFunction; i++ ) {
		vmFunction_t *fn = &ctx->functionPool[i];

		if ( !VM_WASM_EmitFunction( ctx, fn ) ) {
			return 0;
		}
	}

	BinaryenModuleOptimize( ctx->module );

	return BinaryenModuleValidate( ctx->module );
}

static void VM_WASM_ReleaseModule( vmContext_t *ctx ) {
	BinaryenModuleDispose( ctx->module );
}

static void VM_WASM_InitModule( vmContext_t *ctx ) {
	ctx->module = BinaryenModuleCreate();

	BinaryenSetMemory( ctx->module, 0, -1, NULL, NULL, NULL, NULL, NULL, NULL, 0, false, false, NULL );

	/* setup features */
	BinaryenModuleSetFeatures( ctx->module, BinaryenFeatureMutableGlobals() | BinaryenFeatureNontrappingFPToInt() |
	                                            BinaryenFeatureBulkMemory() | BinaryenFeatureSignExt() | BinaryenFeatureBulkMemoryOpt() );

	/* cache types for function signatures */
	BinaryenType types[MAX_FUNCTION_ARGS];

	for ( int i = 0; i < MAX_FUNCTION_ARGS; i++ ) {
		types[i] = BinaryenTypeInt32();
	}

	for ( int i = 0; i < MAX_FUNCTION_ARGS; i++ ) {
		ctx->paramsTypes[i] = BinaryenTypeCreate( types, i );
	}

	/* setup imports */
	BinaryenAddMemoryImport( ctx->module, "0", "env", "memory", 0 );

	BinaryenAddFunctionImport( ctx->module, "load4", "env", "load4", ctx->paramsTypes[1], BinaryenTypeInt32() );
	BinaryenAddFunctionImport( ctx->module, "load2", "env", "load2", ctx->paramsTypes[1], BinaryenTypeInt32() );
	BinaryenAddFunctionImport( ctx->module, "load1", "env", "load1", ctx->paramsTypes[1], BinaryenTypeInt32() );
	BinaryenAddFunctionImport( ctx->module, "store4", "env", "store4", ctx->paramsTypes[2], BinaryenTypeNone() );
	BinaryenAddFunctionImport( ctx->module, "store2", "env", "store2", ctx->paramsTypes[2], BinaryenTypeNone() );
	BinaryenAddFunctionImport( ctx->module, "store1", "env", "store1", ctx->paramsTypes[2], BinaryenTypeNone() );
	BinaryenAddFunctionImport( ctx->module, "blockcopy", "env", "blockcopy", ctx->paramsTypes[3], BinaryenTypeNone() );
	BinaryenAddFunctionImport( ctx->module, "syscall", "env", "syscall", ctx->paramsTypes[2], BinaryenTypeInt32() );

	/* setup exports */
	BinaryenAddFunctionExport( ctx->module, "vmMain", "vmMain" );

	/* setup indirect call table */
	int indirectCallTableSize = MAX_SYSCALLS + ctx->header->instructionCount * 2;

	BinaryenAddTable( ctx->module, "0", indirectCallTableSize, indirectCallTableSize, BinaryenTypeFuncref() );

	/* setup indirect call adapters */
	{
		const char *names[MAX_SYSCALLS];
		const char *name = "syscall";

		for ( int i = 0; i < MAX_SYSCALLS; i++ ) {
			names[i] = name;
		}

		BinaryenAddActiveElementSegment( ctx->module, "0", name, names, ARRAY_SIZE( names ), VM_WASM_Constant( ctx, 0 ) );
	}

	for ( int i = 1; i < MAX_FUNCTION_ARGS; i++ ) {
		BinaryenExpressionRef params[MAX_FUNCTION_ARGS];
		BinaryenExpressionRef address;
		BinaryenExpressionRef index;
		BinaryenExpressionRef call;
		char name[32];

		snprintf( name, sizeof( name ), "indirect%d", i - 1 );

		/* forward stack pointer */
		params[0] = BinaryenLocalGet( ctx->module, 0, BinaryenTypeInt32() );

		/* fill args from emulated stack */
		for ( int j = 0; j < i - 1; j++ ) {
			BinaryenExpressionRef addr = VM_WASM_StackAddress( ctx, 8 + j * 4 );
			params[1 + j] = BinaryenCall( ctx->module, "load4", &addr, 1, BinaryenTypeInt32() );
		}

		/* the indirect call table has two entries for each function -
		   1. pointer to the correct adapter to use when calling the function
		   2. pointer to the actual function

		   the original function address is passed as an argument to the
		   adapter, use it to ge the actual function  */
		address = BinaryenLocalGet( ctx->module, 1, BinaryenTypeInt32() );
		index = BinaryenBinary( ctx->module, BinaryenAddInt32(), VM_WASM_Constant( ctx, MAX_SYSCALLS + ctx->header->instructionCount ), address );
		call = BinaryenCallIndirect( ctx->module, "0", index, params, i, ctx->paramsTypes[i], BinaryenTypeInt32() );

		BinaryenAddFunction( ctx->module, name, ctx->paramsTypes[2], BinaryenTypeInt32(), NULL, 0, call );
	}
}

/* -- qvm bytecode parsing -------------------------------------------------- */

typedef struct {
	int offset;
	vmExpr_t *value;
} vmCachedLocal_t;

#if 0

static void VM_RemoveBlock( vmFunction_t *fn, vmBlock_t *block ) {
	LIST_REMOVE( fn->blocks, block );
}

static void VM_RemoveInstruction( vmBlock_t *block, vmExpr_t *instr ) {
	vmExpr_t *tail = block->instrs.prev;

	if ( instr == tail ) {
		block->target = NULL;
		block->table = NULL;
	}

	LIST_REMOVE( block->instrs, instr );
}

#endif

static vmBlock_t **VM_AllocTableTargets( vmContext_t *ctx, int n ) {
	vmBlock_t **targets;

	if ( ( ctx->nextTableTarget + n ) > ctx->maxTableTargets ) {
		fprintf( stderr, "Overflowed targets buffer\n" );
		return NULL;
	}

	targets = ctx->tableTargets + ctx->nextTableTarget;

	ctx->nextTableTarget += n;

	return targets;
}

static vmJumpTable_t *VM_AllocTable( vmContext_t *ctx ) {
	vmJumpTable_t *table;

	if ( ctx->nextTable >= ctx->maxTables ) {
		fprintf( stderr, "Overflowed tables buffer\n" );
		return NULL;
	}

	table = &ctx->tablePool[ctx->nextTable++];

	memset( table, 0, sizeof( *table ) );

	return table;
}

static void VM_AppendInstruction( vmContext_t *ctx, vmBlock_t *block, vmExpr_t *instr ) {
	(void)ctx;

	LIST_APPEND( block->instrs, instr );
}

static vmBlock_t *VM_AllocBlock( vmContext_t *ctx, int instruction );

static vmBlock_t *VM_SplitBlock( vmContext_t *ctx, vmFunction_t *fn, int instruction ) {
	vmBlock_t *splitBlock;
	vmExpr_t *splitAfter;
	vmBlock_t *newBlock;
	vmExpr_t *tailA;
	vmExpr_t *headB;
	vmExpr_t *tailB;

	splitBlock = NULL;
	splitAfter = NULL;

	LIST_FOR_EACH( vmBlock_t, fn->blocks, block ) {
		if ( block->instruction == instruction ) {
			return block;
		}

		LIST_FOR_EACH( vmExpr_t, block->instrs, instr ) {
			if ( instruction > instr->instruction && instruction < instr->next->instruction ) {
				splitBlock = block;
				splitAfter = instr;
				break;
			}
		}
	}

	tailA = splitAfter;
	headB = splitAfter->next;
	tailB = splitBlock->instrs.prev;

	if ( !splitBlock || !splitAfter ) {
		fprintf( stderr, "Found no block to split at instruction %d\n", instruction );
		return NULL;
	}

	if ( !( newBlock = VM_AllocBlock( ctx, instruction ) ) ) {
		return NULL;
	}

	LIST_INSERT_AFTER( fn->blocks, splitBlock, newBlock );

	/* setup new block */
	tailB->next = &newBlock->instrs;
	headB->prev = &newBlock->instrs;
	newBlock->instrs.next = headB;
	newBlock->instrs.prev = tailB;
	newBlock->target = splitBlock->target;
	newBlock->table = splitBlock->table;

	/* truncate old block */
	tailA->next = &splitBlock->instrs;
	splitBlock->instrs.prev = tailA;
	splitBlock->target = NULL;
	splitBlock->table = NULL;

	return newBlock;
}

static void VM_AppendBlock( vmContext_t *ctx, vmFunction_t *fn, vmBlock_t *block ) {
	(void)ctx;

	LIST_APPEND( fn->blocks, block );
}

static vmBlock_t *VM_AllocBlock( vmContext_t *ctx, int instruction ) {
	vmBlock_t *block;

	if ( ctx->nextBlock >= ctx->maxBlocks ) {
		fprintf( stderr, "Overflowed blocks buffer\n" );
		return NULL;
	}

	block = &ctx->blockPool[ctx->nextBlock++];

	memset( block, 0, sizeof( *block ) );

	block->instruction = instruction;

	LIST_INIT( block->instrs );

	return block;
}

static vmExpr_t *VM_AllocExpression( vmContext_t *ctx ) {
	vmExpr_t *expr;

	if ( ctx->nextExpr >= ctx->maxExprs ) {
		fprintf( stderr, "Overflowed expression buffer\n" );
		return NULL;
	}

	expr = &ctx->exprPool[ctx->nextExpr++];

	memset( expr, 0, sizeof( *expr ) );

	return expr;
}

static vmFunction_t *VM_AllocFunction( vmContext_t *ctx, int instruction ) {
	vmFunction_t *fn;

	if ( ctx->nextFunction >= ctx->maxFunctions ) {
		fprintf( stderr, "Overflowed function buffer\n" );
		return NULL;
	}

	fn = &ctx->functionPool[ctx->nextFunction++];

	memset( fn, 0, sizeof( *fn ) );

	fn->instruction = instruction;

	LIST_INIT( fn->blocks );

	return fn;
}

static int VM_RecoverJumpTable( vmContext_t *ctx, vmFunction_t *fn, vmExpr_t *instr, vmJumpTable_t *tbl ) {
	vmExpr_t *addr = instr->left;
	int target;
	int i;

	/* indirect unconditional jumps use a jump table, recover it */
	if ( addr->op == OP_LOAD4 ) {
		vmExpr_t *offset;
		vmExpr_t *table;
		vmExpr_t *index;

		/* offset + tableAddress */
		if ( addr->left->op == OP_ADD ) {
			offset = addr->left->left;
			table = addr->left->right;

			/* offset is generated by shifting the index, tableAddress is a constant */
			if ( offset->op == OP_LSH && table->op == OP_CONST ) {
				index = offset->left;

				/* index should be being loaded from a local */
				if ( index->op == OP_LOAD4 && index->left->op == OP_LOCAL &&                     /* */
				     tbl->lowerIndex->op == OP_LOAD4 && tbl->lowerIndex->left->op == OP_LOCAL && /* */
				     tbl->upperIndex->op == OP_LOAD4 && tbl->upperIndex->left->op == OP_LOCAL ) {
					/* index should be the same value compared against the upper and lower bounds */
					if ( index->left->constant == tbl->lowerIndex->left->constant &&
					     index->left->constant == tbl->upperIndex->left->constant ) {
						/* bounds should be a constant */
						if ( tbl->lowerBound->op == OP_CONST && tbl->upperBound->op == OP_CONST ) {
							int tableAddress = table->constant;
							int lowerBound = tbl->lowerBound->constant;
							int upperBound = tbl->upperBound->constant;
							int numTargets = upperBound - lowerBound + 1;
							vmBlock_t *targetBlock;

							if ( !( tbl->targets = VM_AllocTableTargets( ctx, numTargets ) ) ) {
								return 0;
							}

							tbl->numTargets = numTargets;

							for ( i = lowerBound; i <= upperBound; i++ ) {
								target = VM_Constant4( ctx->data, tableAddress + i * 4 );

								if ( !( targetBlock = VM_SplitBlock( ctx, fn, target ) ) ) {
									return 0;
								}

								tbl->targets[i - lowerBound] = targetBlock;
							}

							if ( tbl->lowerGuard->constant == tbl->upperGuard->constant ) {
								if ( !( targetBlock = VM_SplitBlock( ctx, fn, tbl->lowerGuard->constant ) ) ) {
									return 0;
								}

								tbl->defaultTarget = targetBlock;

								/* for switch statements with a default case, there's no need to emit the
								   guard ops. the host will have to generate its own variant of that code
								   in order to support the default case. however, the conditional jumps
								   can't be removed right now, due to how the jump structures are
								   linearly allocated per-jump */
								tbl->lowerGuard->constant = -1;
								tbl->upperGuard->constant = -1;
							}

							/* swap out the address generation with the original index.
							   tableAddress is offset to account for the lower bound,
							   need to reapply if lower bound is non-zero */
							if ( tbl->lowerBound ) {
								/* convert load to sub */
								addr->op = OP_SUB;
								addr->left = index;
								addr->right = tbl->lowerBound;
							} else {
								/* swap in index address */
								addr->left = index->left;
							}

							return 1;
						}
					}
				}
			}
		}
	}

	return 0;
}

static int VM_RecoverBlocks( vmContext_t *ctx, vmFunction_t *fn ) {
	vmCachedLocal_t localPool[256];
	vmJumpTable_t table;
	int nextLocal;

#define RESET_TABLE_STATE()                                                                                                                \
	do {                                                                                                                                   \
		memset( &table, 0, sizeof( table ) );                                                                                              \
		nextLocal = 0;                                                                                                                     \
	} while ( 0 )

	RESET_TABLE_STATE();

	LIST_FOR_EACH( vmBlock_t, fn->blocks, block ) {
		vmExpr_t *tail = NULL;

		LIST_FOR_EACH( vmExpr_t, block->instrs, instr ) {
			tail = instr;

			switch ( instr->op ) {
				case OP_STORE4:
					/* cache any locals that are stored (may be a spilled constant) */
					if ( instr->left->op == OP_LOCAL ) {
						assert( nextLocal < ARRAY_SIZE( localPool ) );

						vmCachedLocal_t *local = &localPool[nextLocal++];
						local->offset = instr->left->constant;
						local->value = instr->right;
					}
					break;

				case OP_LTI:
				case OP_GTI:
					/* track most recent table bounds comparison ops */
					{
						vmExpr_t **guard = instr->op == OP_LTI ? &table.lowerGuard : &table.upperGuard;
						vmExpr_t **index = instr->op == OP_LTI ? &table.lowerIndex : &table.upperIndex;
						vmExpr_t **bound = instr->op == OP_LTI ? &table.lowerBound : &table.upperBound;

						*guard = instr;
						*index = instr->left;
						*bound = instr->right;

						/* bounds are always constant, but may have been spilled to a local */
						if ( ( *bound )->op == OP_LOAD4 ) {
							for ( int i = 0; i < nextLocal; i++ ) {
								vmCachedLocal_t *local = &localPool[i];

								if ( local->offset == ( *bound )->left->constant ) {
									*bound = local->value;
									break;
								}
							}
						}
					}
					break;
			}
		}

		if ( tail ) {
			vmJumpTable_t *targetTable = NULL;
			vmBlock_t *targetBlock = NULL;

			if ( VM_IsUnconditionalJump( tail->op ) ) {
				if ( tail->left->op == OP_CONST ) {
					if ( !( targetBlock = VM_SplitBlock( ctx, fn, tail->left->constant ) ) ) {
						return 0;
					}
				} else {
					if ( !VM_RecoverJumpTable( ctx, fn, tail, &table ) ) {
						return 0;
					}

					if ( !( targetTable = VM_AllocTable( ctx ) ) ) {
						return 0;
					}

					*targetTable = table;
				}

			} else if ( VM_IsConditionalJump( tail->op ) ) {
				if ( !( targetBlock = VM_SplitBlock( ctx, fn, tail->constant ) ) ) {
					return 0;
				}
			}

			/* the original block may have been split, advance to the correct block */
			if ( block->instrs.prev != tail ) {
				block = block->next;
				assert( block->instrs.prev == tail );
				assert( blockNext == block->next );
			}

			block->target = targetBlock;
			block->table = targetTable;

			/* OP_LTI / OP_GTI are the only valid terminators in the table indexing sequence */
			if ( tail->op != OP_LTI && tail->op != OP_GTI ) {
				RESET_TABLE_STATE();
			}
		}
	}

#if 0
	/* remove jump table guards that are no longer necessary */
	LIST_FOR_EACH( vmBlock_t, fn->blocks, block ) {
		vmExpr_t *tail = block->instrs.prev;

		if ( ( tail->op == OP_LTI || tail->op == OP_GTI ) && tail->constant == -1 ) {
			VM_RemoveInstruction( block, tail );
		}

		/* FIXME need to have edges between blocks so blocks branching to empty blocks can be updated */
		if ( LIST_IS_EMPTY( block->instrs ) ) {
			VM_RemoveBlock( fn, block );
		}
	}
#endif

	return 1;
}

static int VM_ParseFunction( vmContext_t *ctx, int *pc, int *ic ) {
	vmExpr_t *ops[128];
	vmFunction_t *fn;
	vmBlock_t *block;
	vmExpr_t *expr;
	int pushed;
	int top;

	if ( !( fn = VM_AllocFunction( ctx, *ic ) ) ) {
		return 0;
	}

	block = NULL;
	pushed = 0;
	top = 0;

	while ( *ic < ctx->header->instructionCount ) {
		if ( top >= ARRAY_SIZE( ops ) - 1 ) {
			fprintf( stderr, "Overflowed operation buffer while parsing function\n" );
			return 0;
		}

		if ( !block ) {
			if ( !( block = VM_AllocBlock( ctx, *ic ) ) ) {
				return 0;
			}

			VM_AppendBlock( ctx, fn, block );
		}

		/* parse expression */
		if ( !( expr = VM_AllocExpression( ctx ) ) ) {
			return 0;
		}

		expr->instruction = *ic;
		*ic += 1;

		expr->op = ctx->code[*pc];
		*pc += 1;

		if ( VM_HasConstant4( expr->op ) ) {
			expr->constant = VM_Constant4( ctx->code, *pc );
			*pc += 4;
		} else if ( VM_HasConstant1( expr->op ) ) {
			expr->constant = VM_Constant1( ctx->code, *pc );
			*pc += 1;
		}

#if 0
		printf("ic %d, op %s, c %d\n", expr->instruction, opnames[expr->op], expr->constant);
#endif

		if ( VM_IsBinary( expr->op ) ) {
			expr->right = ops[--top];
			expr->left = ops[--top];
		}

		if ( VM_IsUnary( expr->op ) ) {
			expr->left = ops[--top];
		}

		if ( VM_ProducesResult( expr->op ) ) {
			ops[top++] = expr;
		}

		if ( VM_IsStatement( expr->op ) ) {
			VM_AppendInstruction( ctx, block, expr );
		}

		if ( VM_IsUnconditionalJump( expr->op ) || VM_IsConditionalJump( expr->op ) || VM_IsReturn( expr->op ) ) {
			block = NULL;
		}

		/* track stack frame information */
		if ( expr->op == OP_ENTER ) {
			fn->frameSize = expr->constant;
		} else if ( expr->op == OP_LOCAL ) {
			int paramIndex = VM_LocalParamIndex( fn->frameSize, expr->constant );
			int valueIndex = VM_LocalValueIndex( fn->frameSize, expr->constant );

			if ( paramIndex >= fn->numParams ) {
				fn->numParams = paramIndex + 1;
			}

			if ( valueIndex >= fn->numValues ) {
				fn->numValues = valueIndex + 1;
			}
		}

		/* check if the function requires a fully emulated stack or not */
		if ( expr->left && expr->left->op == OP_LOCAL ) {
			if ( expr->op == OP_LOAD4 || expr->op == OP_LOAD2 || expr->op == OP_LOAD1 || /* */
			     expr->op == OP_STORE4 || expr->op == OP_STORE2 || expr->op == OP_STORE1 ) {
				/* using the local to load or store is fine */
			} else {
				int paramIndex = VM_LocalParamIndex( fn->frameSize, expr->left->constant );
				int valueIndex = VM_LocalValueIndex( fn->frameSize, expr->left->constant );

				if ( paramIndex >= 0 ) {
					/* if op is OP_ARG, the address of the stack variable is being bassed to
					   another function. if op isn't OP_ARG, the function likely has a
					   variable number of params */
					fn->needParamsStack = 1;
				} else if ( valueIndex >= 0 ) {
					fn->needValuesStack = 1;
				} else {
					fprintf( stderr, "Function accessing stack address outside of locals range\n" );
					return 0;
				}
			}
		}

		if ( expr->right && expr->right->op == OP_LOCAL ) {
			int paramIndex = VM_LocalParamIndex( fn->frameSize, expr->right->constant );
			int valueIndex = VM_LocalValueIndex( fn->frameSize, expr->right->constant );

			if ( paramIndex >= 0 ) {
				fn->needParamsStack = 1;
			} else if ( valueIndex >= 0 ) {
				fn->needValuesStack = 1;
			} else {
				fprintf( stderr, "Function accessing stack address outside of locals range\n" );
				return 0;
			}
		}

		/* check for end of function */
		if ( expr->op == OP_PUSH ) {
			pushed = 1;
		} else if ( expr->op == OP_LEAVE && pushed ) {
			break;
		}
	}

	if ( fn->needParamsStack ) {
		fn->numParams = 0;
	}

	if ( fn->needValuesStack ) {
		fn->numValues = 0;
	}

	if ( !VM_RecoverBlocks( ctx, fn ) ) {
		fprintf( stderr, "Failed to recover blocks\n" );
		return 0;
	}

	return 1;
}

static int VM_ParseModule( vmContext_t *ctx ) {
	int pc, ic;

	pc = ic = 0;

	while ( ic < ctx->header->instructionCount ) {
		if ( !VM_ParseFunction( ctx, &pc, &ic ) ) {
			return 0;
		}
	}

	return 1;
}

static void VM_ReleasePools( vmContext_t *ctx ) {
	free( ctx->functionPool );
	free( ctx->blockPool );
	free( ctx->exprPool );
	free( ctx->tablePool );
}

static void VM_AllocatePools( vmContext_t *ctx ) {
	int maxBlocksInFunction;
	int totalFunctions;
	int totalBlocks;
	int totalTables;
	int numBlocks;
	int lastOp;
	int pushed;
	int pc, ic;
	int op;

	maxBlocksInFunction = 0;
	totalFunctions = 0;
	totalBlocks = 0;
	totalTables = 0;
	numBlocks = 0;

	for ( pc = 0, ic = 0; ic < ctx->header->instructionCount; ic++ ) {
		op = ctx->code[pc];
		pc += 1;

		if ( VM_HasConstant4( op ) ) {
			pc += 4;
		} else if ( VM_HasConstant1( op ) ) {
			pc += 1;
		}

		if ( op == OP_ENTER ) {
			totalFunctions += 1;
			numBlocks += 1;
		}

		if ( op == OP_PUSH ) {
			pushed = 1;
		}

		if ( VM_IsUnconditionalJump( op ) ) {
			/* add two, could split block at target */
			numBlocks += 2;

			if ( lastOp != OP_CONST ) {
				totalTables += 1;
			}
		} else if ( VM_IsConditionalJump( op ) ) {
			/* add two, could split block at target */
			numBlocks += 2;
		} else if ( VM_IsReturn( op ) ) {
			if ( pushed ) {
				totalBlocks += numBlocks;

				if ( numBlocks > maxBlocksInFunction ) {
					maxBlocksInFunction = numBlocks;
				}

				numBlocks = 0;
			} else {
				numBlocks += 1;
			}
		}

		lastOp = op;
	}

	ctx->maxFunctions = totalFunctions;
	ctx->functionPool = calloc( ctx->maxFunctions, sizeof( vmFunction_t ) );

	ctx->maxBlocks = ( ( totalBlocks + 31 ) / 32 ) * 32;
	ctx->blockPool = calloc( ctx->maxBlocks, sizeof( vmBlock_t ) );

	ctx->maxExprs = ctx->header->instructionCount;
	ctx->exprPool = calloc( ctx->maxExprs, sizeof( vmExpr_t ) );

	ctx->maxTables = ( ( totalTables + 31 ) / 32 ) * 32;
	ctx->tablePool = calloc( ctx->maxTables, sizeof( vmJumpTable_t ) );

	ctx->maxTableTargets = ctx->maxBlocks;
	ctx->tableTargets = calloc( ctx->maxTableTargets, sizeof( vmBlock_t * ) );

	ctx->maxTableIndices = maxBlocksInFunction;
	ctx->tableIndices = calloc( ctx->maxTableIndices, sizeof( BinaryenIndex ) );
}

static void VM_ReleaseContext( vmContext_t *ctx ) {
	VM_ReleasePools( ctx );
}

static void VM_InitContext( vmContext_t *ctx, const void *buffer ) {
	memset( ctx, 0, sizeof( *ctx ) );

	ctx->header = buffer;

	if ( ctx->header->vmMagic == VM_MAGIC_VER2 ) {
		assert( ctx->header->jtrgLength >= 0 );
	}

	assert( ctx->header->codeLength >= 0 );
	assert( ctx->header->dataLength >= 0 );
	assert( ctx->header->litLength >= 0 );
	assert( ctx->header->bssLength >= 0 );

	ctx->code = (const uint8_t *)ctx->header + ctx->header->codeOffset;
	ctx->data = (const uint8_t *)ctx->header + ctx->header->dataOffset;

	VM_AllocatePools( ctx );
}

int VM_Compile( const void *buffer, void **binary, int *size, char **text ) {
	vmContext_t ctx;
	int res;

	res = 0;

	VM_InitContext( &ctx, buffer );

	VM_WASM_InitModule( &ctx );

	if ( !VM_ParseModule( &ctx ) ) {
		goto error;
	}

	if ( !VM_WASM_CompileModule( &ctx ) ) {
		goto error;
	}

	if ( binary ) {
		BinaryenModuleAllocateAndWriteResult res = BinaryenModuleAllocateAndWrite( ctx.module, NULL );
		*binary = res.binary;
		*size = res.binaryBytes;
	}

	if ( text ) {
		*text = BinaryenModuleAllocateAndWriteText( ctx.module );
	}

	res = 1;

error:
	VM_WASM_ReleaseModule( &ctx );

	VM_ReleaseContext( &ctx );

	return res;
}

/* -------------------------------------------------------------------------- */

#ifndef __EMSCRIPTEN__

static int process( const char *filename, int writeText ) {
	int res, wasmSize;
	void *qvm, *wasm;
	char *text;

	qvm = NULL;
	wasm = NULL;
	text = NULL;
	res = 0;

	/* open input */
	{
		FILE *input;
		int size;

		if ( !( input = fopen( filename, "rb" ) ) ) {
			fprintf( stderr, "Failed to open %s\n", filename );
			return 0;
		}

		fseek( input, 0, SEEK_END );
		size = (int)ftell( input );
		fseek( input, 0, SEEK_SET );

		qvm = malloc( size );
		fread( qvm, 1, size, input );
		fclose( input );
	}

	if ( !VM_Compile( qvm, &wasm, &wasmSize, writeText ? &text : NULL ) ) {
		return 0;
	}

	/* save module binary */
	{
		char outname[PATH_MAX];
		FILE *output;

		strlcpy( outname, filename, sizeof( outname ) );
		strlcat( outname, ".wasm", sizeof( outname ) );

		if ( !( output = fopen( outname, "wb" ) ) ) {
			fprintf( stderr, "Failed to open %s\n", outname );
			goto error;
		}

		fwrite( wasm, 1, wasmSize, output );

		fclose( output );
	}

	/* save debug output */
	if ( writeText ) {
		char outname[PATH_MAX];
		FILE *output;

		strlcpy( outname, filename, sizeof( outname ) );
		strlcat( outname, ".wasm.txt", sizeof( outname ) );

		if ( !( output = fopen( outname, "wb" ) ) ) {
			fprintf( stderr, "Failed to open %s\n", outname );
			goto error;
		}

		fputs( text, output );

		fclose( output );
	}

	res = 1;

error:
	free( qvm );
	free( wasm );
	free( text );

	return res;
}

int main( int argc, char *argv[] ) {
	int writeText = 0;
	int i = 1;

	if ( argc < 2 ) {
		fprintf( stderr, "Usage: qvm2wasm [-text] path/to/qvm\n" );
		return EXIT_FAILURE;
	}

	if ( !strcmp( argv[i], "-text" ) ) {
		writeText = 1;
		i = 2;
	}

	while ( i < argc ) {
		if ( !process( argv[i], writeText ) ) {
			return EXIT_FAILURE;
		}
		i++;
	}

	return EXIT_SUCCESS;
}

#endif
