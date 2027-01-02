/*
 * =====================================================================================
 *
 *       Filename:  astnodes.h
 *
 *    Description:  Complete AST node definitions for Structured Text Language
 *
 *        Version:  1.0
 *        Created:  09/01/2026
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Ming Zhi( woodhead99@gmail.com )
 *   Organization:
 *
 *      Copyright:  2026 Ming Zhi( woodhead99@gmail.com )
 *
 *        License:  Licensed under GPL-3.0. You may not use this file except in
 *                  compliance with the License. You may find a copy of the
 *                  License at 'http://www.gnu.org/licenses/gpl-3.0.html'
 *
 * =====================================================================================
 */

#pragma once

#include <vector>
#include <string>
#include <memory>
#include "rpc.h"
#include "stast.h"
#include "stclsids.h"

namespace antlr4 { class Token; }
namespace stc
{

// Symbol kinds are bit flags. An API that takes an enumSymKind
// for lookup accepts a combination (OR-ed) of kinds; symUnknown
// (0) means "any kind" / no filter. A declared symbol itself
// always carries exactly one kind bit.
enum enumSymKind {
    symUnknown = 0,
    symVariable = 0x01,      // variable, incl. FB instances and vars with AT addresses
    symEnumValue = 0x02,     // enumerated value constant
    symDataType = 0x04,      // named data type from TYPE...END_TYPE
    symProgram = 0x08,
    symFunctionBlock = 0x10,
    symFunction = 0x20,
    symMethod = 0x40,
    symInterface = 0x80,
    symNamespace = 0x100,
    symClass = 0x200,
    symProperty = 0x400,
    symAccess = 0x800,
    symResource = 0x1000,
    symTask = 0x2000,
    symNamedValue = 0x4000,   // named value, similiar to enum value
    symPropertyPrototype = 0x8000,
    symMethodPrototype = 0x10000,
};

// Symbol kinds acceptable as the declared type of a variable or
// member. A bare type name is parsed the same way for all of
// them (simple_type_access / instance_path); the symbol kind at
// resolution time decides whether it is a data type, an FB, a
// class or an interface instance.
constexpr enumSymKind symVarTypeMask = ( enumSymKind )(
    symDataType | symFunctionBlock |
    symClass | symInterface );

// Forward declarations
class CStDeclNode;
class CStStmtNode;
struct CStExprBase;
class CStTypeNode;
class CStVarDeclNode;
class CStSymbol;
class CStScope;
class CStSymbol;
struct CStParseContext;

using MemberInit=std::vector< std::pair< std::string, ObjPtr > > ;

struct CStSymbolDeclNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    CStSymbol* m_pSymbol = nullptr;
    CStSymbolDeclNode() : super()
    {}

    virtual bool IsSymbolResolved() const
    { return false; }

    virtual gint32 ResolveSymbol(
        void* pctx, enumSymKind iSymKind )
    { return ERROR_FAIL; }

    const stdstr& GetName() const;
};

// ============================================================================
// Expression Nodes
// ============================================================================

/**
 * @brief Base class for all expression nodes
 */
struct CStExprBase : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    CStExprBase() : super()
    {}

    virtual bool IsSymbolResolved() const
    { return false; }
    virtual gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind )
    { return ERROR_FAIL; }

    HANDLE m_hDeclNode = INVALID_HANDLE;
    virtual std::string GetNodeInfo() const override;
    virtual std::string GetSignature() const override;
    antlr4::Token*       m_pStart = nullptr;
    antlr4::Token*       m_pStop = nullptr;

    inline void SetTokens(
        antlr4::Token* pStart,
        antlr4::Token* pStop )
    { m_pStart = pStart, m_pStop = pStop; }

    antlr4::Token* Start()
    { return m_pStart; }

    antlr4::Token* Stop()
    { return m_pStop; }
};

/**
 * @brief Literal expression (numbers, strings, booleans, etc.)
 */
struct CStLiteralExpr : public CStExprBase
{
    typedef CStExprBase super;

    enum enumLiteralType {
        ltNumber,
        ltString,
        ltWString,
        ltBool,
        ltTime,
        ltLTime,
        ltDate,
        ltDateTime,
        ltTimeOfDay
    };

    enumLiteralType m_eLiteralType;
    rpcf::Variant m_oLiteralValue;

    CStLiteralExpr() : super(),
        m_eLiteralType(ltNumber)
    { SetClassId( clsid( CStLiteralExpr ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Identifier expression (variable or function name)
 */
struct CStIdentifierExpr : public CStExprBase
{
    typedef CStExprBase super;

    std::string m_strName;

    CStIdentifierExpr() : super()
    { SetClassId( clsid( CStIdentifierExpr ) ); }

    virtual std::string GetNodeInfo() const override
    { return m_strName; }

    virtual std::string GetSignature() const override
    { return m_strName; }
};

/**
 * @brief Direct address wrapper node, e.g. %IW0.1, %Q*, @IBx.I0
 *
 * Direct addresses are translated quite differently from normal
 * identifiers, so they get a dedicated node instead of reusing
 * CStIdentifierExpr. The node carries both views of the address:
 *  - m_strAddress: the address source text
 *  - m_eAddrType:  the address kind (rpcf, peripheral, or
 *                  peripheral address with a runtime offset)
 *  - m_pParsed:    the parsed address object from the lexer
 *                  (IntVecPtr for peripheral addresses, StrVecPtr
 *                  for rpcf addresses)
 *  - m_pIndex:     the index expression of the indexed form
 *                  '%IW[expr]', empty if not indexed
 */
struct CStDirectAddressNode : public CStExprBase
{
    typedef CStExprBase super;

    enum enumAddrType
    {
        datRpcf,             // '@' rpcf address
        datPeripheral,       // '%' peripheral address
        datPeripheralOffset  // '%' address with a runtime offset, '%IW[expr]'
    };

    std::string m_strAddress;
    enumAddrType m_eAddrType;
    ObjPtr m_pParsed;
    ObjPtr m_pIndex;
    bool m_bPartialAddr = false;

    CStDirectAddressNode() : super(),
        m_eAddrType( datRpcf )
    { SetClassId( clsid( CStDirectAddressNode ) ); }

    virtual std::string GetNodeInfo() const override;
    virtual std::string GetSignature() const override;
};

/**
 * @brief Binary expression (arithmetic, logical, comparison)
 */
struct CStBinaryExpr : public CStExprBase
{
    typedef CStExprBase super;

    enum enumBinaryOp {
        boAdd, boSub, boMul, boDiv, boMod,
        boAnd, boOr, boXor, boEqual, boNotEqual,
        boLessThan, boLessEqual, boGreaterThan, boGreaterEqual, boPower
    };

    enumBinaryOp m_eOperator;
    ObjPtr m_pLeft;
    ObjPtr m_pRight;

    CStBinaryExpr() : super(),
        m_eOperator(boAdd)
    { SetClassId( clsid( CStBinaryExpr ) ); }

    virtual bool IsSymbolResolved() const override;
    virtual gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;
    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Unary expression (NOT, -)
 */
struct CStUnaryExpr : public CStExprBase
{
    typedef CStExprBase super;

    enum enumUnaryOp {
        uoNot,
        uoNeg,
        uoCaret,
    };

    enumUnaryOp m_eOperator;
    ObjPtr m_pOperand;

    CStUnaryExpr() : super(),
        m_eOperator(uoNot)
    { SetClassId( clsid( CStUnaryExpr ) ); }

    virtual std::string GetNodeInfo() const override;
    virtual bool IsSymbolResolved() const override;
    virtual gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;
};

/**
 * @brief Function call expression
 */
struct CStCallExpr : public CStExprBase
{
    typedef CStExprBase super;

    struct CNamedArg
    {
        std::string m_strName;   // formal parameter name
        ObjPtr m_pValue;         // argument expression
        bool m_bOutput;          // true for formal output params (Q => lvalue)

        CNamedArg() : m_bOutput( false ){}
    };

    ObjPtr m_pCallee;
    std::vector< ObjPtr > m_vecArgs;         // positional arguments
    std::vector< CNamedArg > m_vecNamedArgs; // named arguments

    CStCallExpr() : super()
    { SetClassId( clsid( CStCallExpr ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Argument list node (parser accumulator)
 *
 * Collects positional and named arguments during parsing. Its contents
 * are flattened into CStCallExpr when the enclosing call is reduced,
 * so this node is transient and does not appear in the final AST.
 */
struct CStArgListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecArgs;                  // positional
    std::vector< CStCallExpr::CNamedArg > m_vecNamed; // named

    CStArgListNode() : super()
    { SetClassId( clsid( CStArgListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Array access expression
 */
struct CStSubscriptList : public CStExprBase
{
    typedef CStExprBase super;

    // ObjPtr m_pIndex;
    std::vector< ObjPtr > m_vecIndices;
    gint32 m_iRefRank = 0;

    CStSubscriptList() : super()
    { SetClassId( clsid( CStSubscriptList ) ); }

    bool IsSymbolResolved() const override
    {
        for( const auto& pIndex : m_vecIndices )
        {
            if( pIndex.IsEmpty() )
                continue;
            CStExprBase* pExpr = pIndex;
            if( pExpr == nullptr ||
                !pExpr->IsSymbolResolved() )
                return false;
        }
        return true;
    }

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override
    {
        for( auto& pIndex : m_vecIndices )
        {
            if( pIndex.IsEmpty() )
                continue;
            CStExprBase* pExpr = pIndex;
            if( pExpr == nullptr )
                continue;
            gint32 ret = pExpr->ResolveSymbol(
                pctx, iKind );
            if( ERROR( ret ) )
                return ret;
        }
        return 0;
    }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Member access expression (dot operator)
 */
struct CStMemberAccessExpr : public CStExprBase
{
    typedef CStExprBase super;


    std::string m_strMember;
    gint32 m_iRefRank = 0;

    CStMemberAccessExpr() : super()
    { SetClassId( clsid( CStMemberAccessExpr ) ); }

    bool IsRef() const
    { return m_iRefRank == 0; }

    bool IsArray() const
    { return false; }

    virtual bool IsSymbolResolved() const override;
    virtual gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    virtual std::string GetNodeInfo() const override;
};

struct CStInvocationExpr : public CStExprBase
{
    typedef CStExprBase super;


    // method/function declare node
    gint32 m_iRefRank = 0;
    ObjPtr m_pParamList;
    stdstr m_strMethod;

    CStInvocationExpr() : super()
    { SetClassId( clsid( CStInvocationExpr ) ); }

    bool IsRef() const
    { return m_iRefRank == 0; }

    bool IsArray() const
    { return false; }

    virtual bool IsSymbolResolved() const override;
    virtual gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Dereference expression (*ptr)
 */
struct CStDereferenceExpr : public CStExprBase
{
    typedef CStExprBase super;

    ObjPtr m_pPointer;

    CStDereferenceExpr() : super()
    { SetClassId( clsid( CStDereferenceExpr ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Pointer member access (->)
 */
struct CStPointerMemberExpr : public CStExprBase
{
    typedef CStExprBase super;

    ObjPtr m_pPointer;
    std::string m_strMember;

    CStPointerMemberExpr() : super()
    { SetClassId( clsid( CStPointerMemberExpr ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief L-Value wrapper node
 *
 * Wraps expressions that are valid l-values (writable memory locations).
 * This provides a clear boundary for semantic analysis to distinguish
 * l-values from r-values.
 */
struct CStLValueNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    ObjPtr m_pExpression;  // The actual l-value expression (identifier, member access, etc.)

    CStLValueNode() : super()
    { SetClassId( clsid( CStLValueNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Extended L-Value wrapper node
 *
 * Wraps extended l-values that include direct addresses and bit access.
 * This provides a clear boundary for semantic analysis to distinguish
 * extended l-values from standard l-values.
 */
struct CStLValueExtNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    ObjPtr m_pExpression;  // The actual extended l-value expression

    CStLValueExtNode() : super()
    { SetClassId( clsid( CStLValueExtNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Instance path wrapper node
 *
 * Wraps a dotted instance path (e.g. MainProg.Motor1.SensorIn) and carries
 * both views of it:
 *  - m_pExpression: the expression form (CStIdentifierExpr, or a
 *    CStMemberAccessExpr chain) for use in value/l-value contexts;
 *  - m_vecNameComponents: the path components for name-extraction contexts
 *    (derived types, USING namespaces, FOR loop variables).
 */
struct CStInstancePathNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< std::string > m_vecNameComponents;
    ObjPtr m_pExpression;

    CStInstancePathNode() : super()
    { SetClassId( clsid( CStInstancePathNode ) ); }

    /**
     * @brief Join the path components with '.' (e.g. "MainProg.Motor1")
     */
    std::string GetDottedName() const
    {
        std::string strName;
        for( size_t i = 0; i < m_vecNameComponents.size(); i++ )
        {
            if( i > 0 )
                strName += ".";
            strName += m_vecNameComponents[ i ];
        }
        return strName;
    }

    virtual std::string GetNodeInfo() const override;
};

struct CStPrimaryExprNode : public CStExprBase
{
    typedef CStExprBase super;

    CStPrimaryExprNode() : super()
    { SetClassId( clsid( CStPrimaryExprNode ) ); }

    virtual std::string GetNodeInfo() const override
    { return ""; }
    virtual std::string GetSignature() const override
    { return ""; }
};

/**
 * @brief Boundary wrapper for a full expression
 *
 * Marks the root of an expression used in
 * statement position (conditions, loop bounds,
 * case selectors, initializers, call arguments).
 * Like the l-value boundary nodes, it gives the
 * semantic checker a uniform handle on 'a
 * complete expression' and a place to hang
 * result-type info.  Expression-internal
 * consumers (parenthesized factors, array
 * indices, subrange bounds) unwrap it via
 * UnwrapFullExpression().
 */
struct CStExpressionNode : public CStPrimaryExprNode
{
    typedef CStPrimaryExprNode super;

    ObjPtr m_pSubExpr;

    CStExpressionNode() : super()
    { SetClassId( clsid( CStExpressionNode ) ); }

    virtual bool IsSymbolResolved() const override;
    virtual gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    virtual std::string GetNodeInfo() const override;
    virtual std::string GetSignature() const override;
};

/**
 * @brief One array dimension: 'start .. end'
 *
 * Holds the bound expressions as parsed. Per the spec the bounds are
 * constant expressions, but they may reference named constants or
 * enum values and involve arithmetic, so evaluating them requires
 * the variable tables of the semantic phase. The parser performs
 * no numeric evaluation.
 */
struct CStSubrangeNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    ObjPtr m_pStart;
    ObjPtr m_pEnd;

    CStSubrangeNode() : super()
    { SetClassId( clsid( CStSubrangeNode ) ); }

    bool IsSymbolResolved() const;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind );

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Subrange list node (parser accumulator)
 *
 * Collects subranges of the same { start, end } shape during parsing:
 * the dimensions of an array type (flattened into
 * CStArrayTypeNode::m_vecDims) and the case_list_selector labels of a
 * CASE branch (converted to CStCaseStmt::CSelectRange when the case
 * element is reduced). This node is transient and does not appear in
 * the final AST.
 */
struct CStSubrangeListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecRanges;  // CStSubrangeNode items
    gint32 m_iDimCount = -1;    // for variable length array

    CStSubrangeListNode() : super()
    { SetClassId( clsid( CStSubrangeListNode ) ); }

    bool IsSymbolResolved() const;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind );

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Statement list node (parser accumulator)
 *
 * Collects the statements of a block (if/for/while/repeat bodies, POU
 * bodies) during parsing. Its contents are flattened into the owning
 * statement/declaration node when the block is reduced, so this node
 * is transient and does not appear in the final AST.
 */
struct CStStmtListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecStatements;

    CStStmtListNode() : super()
    { SetClassId( clsid( CStStmtListNode ) ); }

    bool IsSymbolResolved() const;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind );

    virtual std::string GetNodeInfo() const override;
};

// ============================================================================
// Type Nodes
// ============================================================================

/**
 * @brief Base class for type nodes
 */
struct CStTypeNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    CStTypeNode() : super()
    {}

    virtual std::string GetNodeInfo() const override;
    virtual std::string GetSignature() const override;
};

/**
 * @brief Basic type node (int, bool, string, etc.)
 */
struct CStConstValueNode : public CStPrimaryExprNode
{
    typedef CStPrimaryExprNode super;

    std::pair< int, Variant > m_oValue;
    CStConstValueNode() : super()
    { SetClassId( clsid( CStConstValueNode ) ); }

    virtual bool IsSymbolResolved() const override
    { return true; }

    virtual gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override
    { return 0; }

    virtual std::string GetNodeInfo() const override;
};

class CStEnumTypeDeclNode;
struct CStEnumValueRef : public CStPrimaryExprNode
{
    typedef CStPrimaryExprNode super;

    stdstr m_strQualified;
    stdstr m_strValue;
    gint32 m_iIndex = -1;

    CStEnumValueRef() : super()
    { SetClassId( clsid( CStEnumValueRef ) ); }

    bool IsSymbolResolved() const override
    { return m_iIndex != -1; }

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    std::string GetNodeInfo() const override;
};

class CStNamedvalTypeDeclNode;
struct CStNamedvalValueRef : public CStPrimaryExprNode
{
    typedef CStPrimaryExprNode super;

    stdstr m_strQualified;
    stdstr m_strValue;
    gint32 m_iIndex = -1;

    CStNamedvalValueRef() : super()
    { SetClassId( clsid( CStNamedvalValueRef ) ); }

    bool IsSymbolResolved() const override
    { return m_iIndex != -1; }

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    std::string GetNodeInfo() const override;
};

struct CStAmbiguousValueRef: public CStPrimaryExprNode
{
    typedef CStPrimaryExprNode super;

    /*stdstr m_strQualified;
    stdstr m_strValue;
    bool m_bHasHash = false;
    bool m_bSimple = false;
    // variable chain parsed for the reference, if any
    ObjPtr m_pVarNode;
    // the node built once the name is visible*/
    ObjPtr m_pResolved;
    CfgPtr m_pRefInfo;
    ObjPtr m_pOrigRef;

    CStAmbiguousValueRef() : super()
    { SetClassId( clsid( CStAmbiguousValueRef) ); }

    bool IsSymbolResolved() const override
    { return !m_pResolved.IsEmpty(); }

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override
    { return ERROR_NOT_IMPL; }

    //! the resolved node, or an empty object while unresolved
    ObjPtr GetResolved() const
    { return m_pResolved; }

    std::string GetNodeInfo() const override;
};

// Helpers for the primary_expr rule. They live in
// their own namespace so the grammar actions stay
// small.
namespace primary_expr
{

/**
 * @brief Build the node for an enum/named-value
 * reference
 *
 * Resolves the type named by 'Type#name', or the
 * symbol bound to the unqualified 'name', and
 * fills in m_hDeclNode/m_iIndex of the returned
 * CStEnumValueRef or CStNamedvalValueRef.
 * Returns a CStAmbiguousValueRef when the type is
 * not visible yet, or an empty ObjPtr after
 * logging an error.
 *
 * @param pCtx      the parse context carrying the
 *                  symbol table

 * @param pRef      the CStEnumValueRef produced
 *                  by enum_value
 */
ObjPtr BuildStValueRefNode(
    CStParseContext* pCtx, ObjPtr pRef );

}

struct CStSymbolicVariableRef: public CStPrimaryExprNode
{
    // this class contains info from
    // variable_access
    typedef CStPrimaryExprNode super;

    // the variable declare node
    stdstr m_strQualified;
    stdstr m_strVarName;
    std::vector< ObjPtr > m_vecMultiElemChain;

    // the trailing multi-bit access 'first' is a type
    // id, and 'second' is a value in  Variant,
    // containing either a cfgptr or a string.  If the
    // type id is TOK_INT, the variant contains a
    // cfgptr with two properties, one is the value,
    // the other the base of the int value to show. And
    // if typeid is TOK_MULTIPART_ACCESS, the variant
    // is a string
    std::pair< int, rpcf::Variant > m_oMbaValue;

    // parameters for a call
    ObjPtr m_pParamList;

    bool m_bThis = false;
    bool m_bSuper = false;
    bool m_bRef = false;
    bool m_bNull = false;
    bool m_bClass = false;
    bool m_bFb = false;
    bool m_bCall = false;
    gint32 m_iRefRank = 0;
    bool m_bConstant = false;

    // to tell if the variable is for read or not
    bool m_bRead = true;

    CStSymbolicVariableRef() : super()
    { SetClassId( clsid( CStSymbolicVariableRef) ); }

    bool IsFbInstance() const
    { return m_bFb; }

    bool IsClassInstance() const
    { return m_bClass; }

    bool IsReference() const
    { return m_bRef; }

    bool IsLvalue() const
    { return false; }

    bool IsConstant() const
    { return m_bConstant; }

    bool IsNull() const
    { return m_bNull; }

    bool IsCall() const
    { return m_bCall; }

    gint32 GetRefRank() const
    { return m_iRefRank; }

    bool IsSymbolResolved() const override;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    std::string GetNodeInfo() const override;
};

namespace primary_expr
{
/**
 * @brief Resolve a symbolic variable/reference node
 *
 * Looks the node's qualified name up in the enclosing scopes
 * and USING lists. On success the declaration node is stored
 * and the m_bFb/m_bClass flags are set from the symbol kind.
 */
gint32 ResolveStSymbolicVariableRef( CStParseContext* pCtx,
    CStSymbolicVariableRef* pRef, enumSymKind iKind );
}

namespace type_decl
{
/**
 * @brief Build the type-declaration node for an unnamed type
 *
 * Takes the configuration produced by simple_spec_init and creates
 * either a CStSimpleTypeDeclNode, or a CStAmbiguousTypeDeclNode
 * when the spec names a type that still has to be resolved.
 *
 * @param pTypeInfo the cfg returned by simple_spec_init
 * @param pTypeNode [out] the created type node
 * @return 0 on success, -EINVAL for a malformed spec, or another
 *         negative status code from object creation
 */
gint32 BuildStSimpleTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode );

/**
 * @brief Build a subrange type node from subrange_spec_init
 *
 * @param pTypeInfo the cfg returned by subrange_spec_init
 * @param pTypeNode [out] a CStSubrangeTypeDeclNode
 */
gint32 BuildStSubrangeTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode );

/**
 * @brief Build an enum type node from enum_spec_init
 *
 * @param pTypeInfo the cfg returned by enum_spec_init
 * @param szName    the enum type's declared name
 * @param pTypeNode [out] a CStEnumTypeDeclNode
 */
gint32 BuildStEnumTypeNode( const ObjPtr& pTypeInfo,
    const char* szName, ObjPtr& pTypeNode );

/**
 * @brief Build a named-value type node from namedval_spec_init
 *
 * @param pTypeInfo the cfg returned by namedval_spec_init
 * @param szName    the named-value type's declared name
 * @param pTypeNode [out] a CStNamedvalTypeDeclNode
 */
gint32 BuildStNamedvalTypeNode( const ObjPtr& pTypeInfo,
    const char* szName, ObjPtr& pTypeNode );

/**
 * @brief Build an array type node from array_spec_init
 *
 * @param pTypeInfo the cfg returned by array_spec_init
 * @param pTypeNode [out] a CStArrayTypeDeclNode, or a
 *                  CStAmbiguousTypeDeclNode when the element
 *                  type still has to be resolved
 */
gint32 BuildStArrayTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode );

/**
 * @brief Build a string type node from string_spec_init
 *
 * @param pTypeInfo the cfg returned by string_spec_init
 * @param pTypeNode [out] a CStStringTypeDeclNode
 */
gint32 BuildStStringTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode );

/**
 * @brief Build a reference type node from ref_spec_init
 *
 * @param pTypeInfo the cfg returned by ref_spec_init
 * @param pTypeNode [out] a CStRefTypeDeclNode, or a
 *                  CStAmbiguousTypeDeclNode when the
 *                  referenced type still has to be resolved
 */
gint32 BuildStRefTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode );

/**
 * @brief Build a struct type node from struct_spec / struct_decl
 *
 * @param pTypeInfo the cfg returned by struct_decl or
 *                  struct_spec_init; the member list, when
 *                  any, is in propStTypeData as an
 *                  ObjVecPtr of member cfgs (name in prop 0,
 *                  the member's spec cfg in propStTypeData)
 * @param pTypeNode [out] a CStStructTypeDeclNode, or a
 *                  CStAmbiguousTypeDeclNode when the struct
 *                  type is named and still has to be resolved
 * @param pctx      the parse context used to resolve member
 *                  types declared by name, nullptr to defer
 *                  them to the struct's own resolution
 */
gint32 BuildStStructTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode, void* pctx = nullptr );

/**
 * @brief Build a type node from any spec cfg
 *
 * Dispatches on the spec's shape: array, inline struct,
 * reference (propStRefRank in the type data), string,
 * subrange, and simple type as the fallback.
 *
 * @param pTypeInfo the type spec cfg
 * @param pTypeNode [out] the created type node
 * @param pctx      the parse context; when given, a type
 *                  declared by name is resolved now, and the
 *                  declared type's node is shared.  When it
 *                  cannot be found yet, an ambiguous node is
 *                  created and queued for a later retry
 */
gint32 BuildStTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode, void* pctx = nullptr );

/**
 * @brief Resolve an in-place, unnamed type reference
 *
 * Looks the name up as a data type and returns the declared
 * type's node, so an in-place declaration (a struct member or
 * a variable's type) shares the named declaration instead of
 * resolving it to its direct type.  Sharing keeps an alias of
 * an array or a struct visible to the code generator.
 *
 * @param pctx     the parse context
 * @param strName  the (possibly qualified) type name
 * @param pTarget  [out] the declared type node
 * @param eKind    acceptable symbol kinds (bit mask); the
 *                 default accepts data types only
 * @return 0 on success, -ENOENT when the name is not declared
 *         yet (the caller should build an ambiguous node and
 *         retry later), or another negative status code
 */
gint32 ResolveInplaceTypeRef( void* pctx,
    const stdstr& strName, ObjPtr& pTarget,
    enumSymKind eKind = symDataType );
}



/**
 * @brief type_decl wrapper node
 *
 * base type declaration 
 * This allows the parent rules to handle a consistent node type.
 */
struct CStTypeDeclNode : public CStSymbolDeclNode
{
    typedef CStSymbolDeclNode super;

    using TYPE_REF =
        std::pair< std::string, CStSymbol* >;
    TYPE_REF m_oTypeRef; 
    // the initialization info
    ObjPtr m_pTypeInit;

    // type specific info
    ObjPtr m_pTypeData;

    // the type id
    gint32 m_iTypeId = -1;

    // the built-in types
    gint32 m_iDirectType = -1;
    gint32 m_iRefRank = 0;

    // the type instance of the m_iDirectType
    HANDLE m_hDirectType;

    // pointer to CStDataTypeDeclNode
    ObjPtr m_pDtd; 

    // the resolving state, used to break cycles between type
    // declarations, e.g. 'a : ARRAY [1..2] OF a'
    enum enumTypeState
    {
        tsUnresolved = 0,   // not resolved yet, may be retried
        tsInProgress,       // on the resolving stack
        tsDone,             // resolved successfully
        tsInvalid           // permanent error, e.g. a cycle
    };

    enumTypeState m_iState = tsUnresolved;

    CStTypeDeclNode() : super()
    {}

    enumTypeState GetTypeState() const
    { return m_iState; }

    /**
     * @brief Mark this node as being resolved
     *
     * @return 0 to proceed, 1 when the node is already
     *         resolved, or -EINVAL when the node is invalid
     *         or already on the resolving stack (a cycle)
     */
    gint32 BeginResolve();

    /**
     * @brief Record the outcome of a resolving attempt
     *
     * A retryable -ENOENT returns the node to tsUnresolved so
     * the next attempt can proceed; any other error marks the
     * node invalid.
     */
    void EndResolve( gint32 ret );

    //! the type-specific part of ResolveSymbol(), without the
    //! cycle state handling
    gint32 ResolveOwnSymbol(
        void* pctx, enumSymKind iSymKind );

    virtual CStTypeDeclNode& operator=(
        const CStTypeDeclNode& rhs );

    bool CheckCyclic( EnumClsid iClsid ) const
    {
        if( GetClsid() != iClsid )
            return false;
        if( m_iRefRank > 0 )
            return false;
        return true;
    }

    bool IsSymbolResolved() const override;
    gint32 ResolveSymbol( void* pctx,
        enumSymKind iSymKind ) override;

    /**
     * @brief Resolve a member of this type
     *
     * The base implementation rejects every name. Struct, FB,
     * class and interface nodes override it with their own
     * search rules. On success pMemberType is the member's
     * declared type node, not the member declaration.
     *
     * @return 0 on success, -ENOENT when the type hierarchy is
     *         not complete yet (retryable), -EINVAL when the
     *         member cannot exist (permanent)
     */
    virtual gint32 LookupMember( CStParseContext* pCtx,
        const stdstr& strName, ObjPtr& pMemberType )
    { return -EINVAL; }

    virtual std::string GetNodeInfo() const override;
    virtual void ReplaceAmbiguousNode(
        CStTypeDeclNode* pAmbiguous );
};

/**
 * @brief Data type specification wrapper node
 *
 * This node wraps various type specifications (basic types, strings, implicit enums)
 * into a uniform node for use in type_spec. This allows type_spec to have a
 * consistent child type instead of handling multiple node type variants.
 */
struct CStDataTypeDeclNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    CStScope* m_pScope;
    std::vector< CStTypeDeclNode* > m_vecTypeDecls;
    std::vector< ObjPtr > m_vecUsings;
    bool m_bPushed = false;

    CStDataTypeDeclNode() : super()
    { SetClassId( clsid( CStDataTypeDeclNode ) ); }

    gint32 ResolveUsingNs( void* pCtx );
    virtual std::string GetNodeInfo() const override;
};

struct CStAmbiguousTypeDeclNode :
    public CStTypeDeclNode
{
    typedef CStTypeDeclNode super;

    CStAmbiguousTypeDeclNode() : super()
    {
        SetClassId( clsid(
            CStAmbiguousTypeDeclNode ) );
    }
    bool IsSymbolResolved() const override
    { return false; }
};

/**
 * @brief Struct type node
 */
struct CStStructTypeDeclNode :
    public CStAmbiguousTypeDeclNode
{
    typedef CStAmbiguousTypeDeclNode super;

    // Struct member
    struct CStructMember
    {
        std::string m_strName;
        HANDLE m_hType;
        ObjPtr m_pInitialValue;
        // for 'AT direct_address', a CStDirectAddressNode
        ObjPtr m_pDirectAddr;
        // for the multibit part access after the address,
        // a cfg with 0: TOK_INT or TOK_MULTPART_ACCESS,
        // 1: the Variant value. Kept as an ObjPtr, not a
        // Variant, so copying a member does not copy a
        // Variant (whose copy constructor rejects the
        // default value)
        ObjPtr m_pMbaValue;
    };

    std::vector< CStructMember > m_vecMembers;
    bool m_bOverlap = false;

    CStStructTypeDeclNode() : super()
    { SetClassId( clsid( CStStructTypeDeclNode ) ); }

    // a struct is fully resolved only after its member types
    // have been resolved; IsSymbolResolved() stays false until
    // ResolveSymbol() has completed once
    bool IsSymbolResolved() const override
    { return m_iDirectType != -1 && m_iState == tsDone; }

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    gint32 LookupMember( CStParseContext* pCtx,
        const stdstr& strName, ObjPtr& pType ) override;

    virtual std::string GetNodeInfo() const override;
};

struct CStSimpleTypeDeclNode :
    public CStAmbiguousTypeDeclNode
{
    typedef CStAmbiguousTypeDeclNode super;

    CStSimpleTypeDeclNode() : super()
    {
        SetClassId( clsid(
            CStSimpleTypeDeclNode ) );
    }

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    bool IsSymbolResolved() const override;
};

struct CStSubrangeTypeDeclNode :
    public CStAmbiguousTypeDeclNode
{
    typedef CStAmbiguousTypeDeclNode super;

    CStSubrangeTypeDeclNode() : super()
    { SetClassId( clsid( CStSubrangeTypeDeclNode ) ); }

    bool IsSymbolResolved() const override;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;
};

struct CStEnumTypeDeclNode :
    public CStAmbiguousTypeDeclNode
{
    typedef CStAmbiguousTypeDeclNode super;

    std::vector< stdstr > m_vecValNames;
    std::vector< CStSymbol* > m_vecValSyms; 
    gint32 m_dwInitIdx = -1;

    CStEnumTypeDeclNode() : super()
    { SetClassId( clsid( CStEnumTypeDeclNode ) ); }

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    bool IsSymbolResolved() const override;
};

struct CStArrayTypeDeclNode :
    public CStAmbiguousTypeDeclNode
{
    ObjPtr m_pElemType;
    ObjPtr m_pElemTypeData;
    gint32 m_iElemTypeId;
    gint32 m_iElemDirectType;

    typedef CStAmbiguousTypeDeclNode super;

    CStArrayTypeDeclNode() : super()
    { SetClassId( clsid( CStArrayTypeDeclNode ) ); }

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    bool IsSymbolResolved() const override;
    virtual std::string GetNodeInfo() const override;
    virtual void ReplaceAmbiguousNode(
        CStTypeDeclNode* pAmbiguous ) override;
};

struct CStStringTypeDeclNode :
    public CStAmbiguousTypeDeclNode
{
    typedef CStAmbiguousTypeDeclNode super;

    CStStringTypeDeclNode() : super()
    { SetClassId( clsid( CStStringTypeDeclNode ) ); }

    // a string type is known by its elementary type and its
    // length expression; there is no name to look up
    bool IsSymbolResolved() const override
    { return m_iDirectType != -1; }
};

struct CStRefTypeDeclNode :
    public CStAmbiguousTypeDeclNode
{
    typedef CStAmbiguousTypeDeclNode super;

    CStRefTypeDeclNode() : super()
    { SetClassId( clsid( CStRefTypeDeclNode ) ); }

    // a reference type is known once the referenced type is
    // known; the node itself has no name and no initializer
    // expression to resolve
    bool IsSymbolResolved() const override;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    void ReplaceAmbiguousNode(
        CStTypeDeclNode* pAmbiguous ) override;
};

struct CStNamedvalTypeDeclNode :
    public CStAmbiguousTypeDeclNode
{
    typedef CStAmbiguousTypeDeclNode super;

    std::vector< stdstr > m_vecValNames;
    std::vector< ObjPtr > m_vecValInit;
    std::vector< CStSymbol* > m_vecValSyms;

    CStNamedvalTypeDeclNode() : super()
    { SetClassId( clsid( CStNamedvalTypeDeclNode ) ); }

    // a named-value type has no derived type to look up: its
    // direct type is recorded at build time, and only the
    // optional initializer expression may still be unresolved.
    // Without this override the inherited
    // CStAmbiguousTypeDeclNode version would always report
    // false, and arrays or aliases of the type would never
    // resolve
    bool IsSymbolResolved() const override;
};

/**
 * @brief Type definition block node
 *
 * Contains all type declarations within a TYPE ... END_TYPE block.
 * This wraps the type_assignments to provide a uniform container.
 */
struct CStTypeDefinitionBlockNode :
    public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecTypeDecls;  // CStTypeDeclNode or CStEnumTypeNode, etc.

    CStTypeDefinitionBlockNode() : super()
    { SetClassId( clsid( CStTypeDefinitionBlockNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Pointer type node
 */
struct CStPointerTypeNode : public CStTypeNode
{
    typedef CStTypeNode super;

    ObjPtr m_pTargetType;

    CStPointerTypeNode() : super()
    { SetClassId( clsid( CStPointerTypeNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Reference type node
 */
struct CStReferenceTypeNode : public CStTypeNode
{
    typedef CStTypeNode super;

    ObjPtr m_pTargetType;

    CStReferenceTypeNode() : super()
    { SetClassId( clsid( CStReferenceTypeNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Derived type node (type alias)
 */
struct CStDerivedTypeNode : public CStTypeNode
{
    typedef CStTypeNode super;

    std::string m_strName;
    std::vector< std::string > m_vecQualifiedName;
    bool m_bGlobalNamespace;
    ObjPtr m_pBaseType;

    CStDerivedTypeNode() : super(),
        m_bGlobalNamespace(false)
    { SetClassId( clsid( CStDerivedTypeNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

// ============================================================================
// Variable Declaration
// ============================================================================

enum enumVarAccessType {
    vaPrivate,
    vaProtected,
    vaPublic,
    vaInternal,
};

/**
 * @brief Variable declaration node
 */
struct CStVarDeclNode : public CStSymbolDeclNode
{
    typedef CStSymbolDeclNode super;

    enum enumVarCategory {
        vcInput,
        vcOutput,
        vcInOut,
        vcLocal,
        vcTemp,
        vcGlobal,
        vcExternal,
        vcAccess
    };

    enum enumVarQualifier {
        vqNone,
        vqConst,
        vqConstant = vqConst,
        vqRetain,
        vqNonRetain,
        vqPersistent
    };

    std::string m_strName;
    std::vector< std::string > m_vecNames;
    HANDLE m_hType;
    ObjPtr m_pInitialValue;
    enumVarCategory m_eCategory;
    enumVarQualifier m_eQualifier;
    enumVarAccessType m_eAccess;
    bool m_bConstant;
    bool m_bExternal;
    std::string m_strDirectAddress;
    bool m_bAtDirectAddress;
    // The CStDirectAddressNode wrapper; kept as a marker for the
    // translator, which emits different code for direct addresses
    ObjPtr m_pDirectAddr;

    CStVarDeclNode() : super(),
        m_eCategory(vcLocal),
        m_eQualifier(vqNone),
        m_eAccess( vaPublic ),
        m_bConstant(false),
        m_bExternal(false),
        m_bAtDirectAddress(false)
    { SetClassId( clsid( CStVarDeclNode ) ); }

    bool IsSymbolResolved() const override;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Build variable declaration nodes from descriptors
 *
 * Shared by the variable-declaration blocks (global, POU IO,
 * locals and temporaries).  Each descriptor is the cfg produced
 * by var_decl_init / global_var_decl:
 *   prop 0            : StrVecPtr, the declared names
 *   propStTypeData    : the type-info cfg
 *   propStDirectAddr  : optional CStDirectAddressNode ('AT ...')
 *   prop 4 / 5        : optional start/stop tokens
 *
 * The type node is built once per descriptor (with pctx, so
 * named types resolve immediately and forward references are
 * queued), then one CStVarDeclNode per name shares it.  The
 * names are also declared as symVariable in the current scope.
 *
 * A malformed descriptor or a failed type build is logged and
 * skipped; the remaining declarations are still built.
 *
 * @param pctx      the parse context
 * @param pDeclList the ObjVecPtr of descriptors
 * @param eCategory variable category for every created node
 * @param bConstant true for a CONSTANT block
 * @param bRetain   true for a RETAIN block
 * @param bNonRetain true for a NON_RETAIN block
 * @param eAccess   access specifier for every created node
 * @param vecOut    [in/out] receives the created CStVarDeclNode
 * @param pOwner    optional parent node for the created vars
 * @return 0 on success (individual failures are logged), or a
 *         negative status code for a malformed argument
 */
namespace var_decl
{
/**
 * @brief Append one descriptor to a descriptor list
 *
 * Both the list and the descriptor come from the variable
 * declaration rules: the list is an ObjVecPtr, the descriptor
 * a single var_decl cfg.  When pList is empty a new vector is
 * created.  Used by the declaration blocks to collect their
 * per-line results.
 */
void AppendStDecl( ObjPtr& pList, const ObjPtr& pDecl );

gint32 BuildStVarDecls( void* pctx, const ObjPtr& pDeclList,
    CStVarDeclNode::enumVarCategory eCategory,
    bool bConstant, bool bRetain, bool bNonRetain,
    enumVarAccessType eAccess,
    std::vector< ObjPtr >& vecOut,
    CStAstNodeBase* pOwner = nullptr );

/**
 * @brief Build var decls on the POU owning the current scope
 *
 * Looks the current scope's owner symbol up and appends the
 * declarations to the matching vector on its POU declaration
 * node (input/output/inout/local/temp).  Used by the function
 * block variable blocks while the POU scope is current.
 *
 * Does nothing when the current scope has no POU owner, so a
 * block of a not-yet-implemented POU kind still parses.
 */
gint32 BuildStVarDeclsForCurrentPou( void* pctx,
    const ObjPtr& pDeclList,
    CStVarDeclNode::enumVarCategory eCategory,
    bool bConstant, bool bRetain,
    bool bNonRetain = false,
    enumVarAccessType eAccess = vaPublic );

/**
 * @brief Record the external variables of the current POU
 *
 * Each descriptor names a (possibly qualified) global variable
 * with a type contract.  The name is resolved in the scope that
 * contains the POU, never declared in the POU scope: an
 * external declaration refers to an existing global.  A
 * CStVarDeclNode with vcExternal and m_bExternal is appended to
 * the POU's m_vecExternalVars (no symbol of its own).
 *
 * An unresolved global or a type mismatch is logged and
 * skipped; a mismatch is a hard error.
 */
gint32 BuildStExternalVars( void* pctx, const ObjPtr& pDeclList,
    bool bConstant = false );
}

// ============================================================================
// Statement Nodes
// ============================================================================

/**
 * @brief Base class for statement nodes
 */
struct CStStmtNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    CStStmtNode() : super()
    {}

    virtual bool IsSymbolResolved() const
    { return false; }

    virtual gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind )
    { return ERROR_NOT_IMPL; }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Assignment statement
 */
struct CStAssignStmt : public CStStmtNode
{
    typedef CStStmtNode super;

    ObjPtr m_pLValue;
    ObjPtr m_pRValue;

    CStAssignStmt() : super()
    { SetClassId( clsid( CStAssignStmt ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Function/Method call statement
 */
struct CStCallStmt : public CStStmtNode
{
    typedef CStStmtNode super;

    ObjPtr m_pCallExpr;

    CStCallStmt() : super()
    { SetClassId( clsid( CStCallStmt ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief If statement
 */
struct CStIfStmt : public CStStmtNode
{
    typedef CStStmtNode super;

    struct CIfBranch
    {
        ObjPtr m_pCondition;
        ObjPtr  m_pStmtList;
    };

    ObjPtr m_pCondition;
    std::vector< ObjPtr > m_vecThenStatements;
    std::vector< CIfBranch > m_vecElseIfBranches;
    std::vector< ObjPtr > m_vecElseStatements;
    std::vector< CIfBranch > m_vecElseIf;
    std::vector< ObjPtr > m_vecElse;

    CStIfStmt() : super()
    { SetClassId( clsid( CStIfStmt ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief If-branch list node (parser accumulator)
 *
 * Collects the else-if branches of an if statement during parsing.
 * Its contents are flattened into CStIfStmt::m_vecElseIfBranches when
 * the if statement is reduced, so this node is transient and does not
 * appear in the final AST.
 */
struct CStIfBranchListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< CStIfStmt::CIfBranch > m_vecBranches;

    CStIfBranchListNode() : super()
    { SetClassId( clsid( CStIfBranchListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief For statement
 */
struct CStForStmt : public CStStmtNode
{
    typedef CStStmtNode super;

    std::string m_strIterator;
    std::string m_strLoopVar;
    ObjPtr m_pInitialValue;
    ObjPtr m_pStartValue;
    ObjPtr m_pEndValue;
    ObjPtr m_pStepValue;
    ObjPtr m_pStmtList;
    std::vector< ObjPtr > m_vecBody;

    CStForStmt() : super()
    { SetClassId( clsid( CStForStmt ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief While statement
 */
struct CStWhileStmt : public CStStmtNode
{
    typedef CStStmtNode super;

    ObjPtr m_pCondition;
    ObjPtr m_pStmtList;
    std::vector< ObjPtr > m_vecBody;

    CStWhileStmt() : super()
    { SetClassId( clsid( CStWhileStmt ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Repeat statement
 */
struct CStRepeatStmt : public CStStmtNode
{
    typedef CStStmtNode super;

    ObjPtr m_pCondition;
    ObjPtr m_pStmtList;
    std::vector< ObjPtr > m_vecBody;

    CStRepeatStmt() : super()
    { SetClassId( clsid( CStRepeatStmt ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Case statement
 */
struct CStCaseStmt : public CStStmtNode
{
    typedef CStStmtNode super;

    struct CSelectRange
    {
        ObjPtr m_pStartValue;
        ObjPtr m_pEndValue;
    };

    struct CCaseBranch
    {
        std::vector< CSelectRange > m_vecSelectors;
        ObjPtr m_pStmtList;
    };

    ObjPtr m_pExpression;
    std::vector< CCaseBranch > m_vecBranches;
    std::vector< ObjPtr > m_vecElse;
    std::vector< ObjPtr > m_vecElseStatements;

    CStCaseStmt() : super()
    { SetClassId( clsid( CStCaseStmt ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Pragma statement
 */
struct CStPragmaStmt : public CStStmtNode
{
    typedef CStStmtNode super;

    enum enumPragmaType {
        ptRegion,
        ptEndRegion,
        ptCodeSection,
        data
    };

    enumPragmaType m_eType;
    std::string m_strName;
    std::string m_strValue;
    ObjPtr m_pCondition;

    CStPragmaStmt() : super(),
        m_eType(ptRegion)
    { SetClassId( clsid( CStPragmaStmt ) ); }

    virtual std::string GetNodeInfo() const override;
};

// ============================================================================
// POU (Program, Function Block, Function) Declaration Nodes
// ============================================================================

/**
 * @brief Base class for POU declaration nodes
 */
struct CStPouDeclNode : public CStTypeDeclNode
{
    typedef CStTypeDeclNode super;

    enum enumPouType {
        ptProgram,
        ptFunctionBlock,
        ptFunction,
        ptClass,
        ptInterface,
        ptMethod,
    };

    enum enumModifier {
        fbmNone,
        fbmStatic,
        fbmAbstract,
        fbmFinal
    };

    enumModifier m_eModifier = fbmNone;
    enumPouType m_ePouType;
    bool m_bInternal = false;
    // declarations from VAR_EXTERNAL: references to global
    // variables, not POU-scope members
    std::vector< ObjPtr > m_vecExternalVars;

    std::string m_strExtends;
    HANDLE m_hBaseType;

    bool m_bReturn = false;
    ObjPtr m_pReturnType;
    std::vector< ObjPtr > m_vecVariables;
    ObjPtr m_pStmtList;
    std::vector< ObjPtr > m_vecInputVars;
    std::vector< ObjPtr > m_vecOutputVars;
    std::vector< ObjPtr > m_vecInOutVars;
    std::vector< ObjPtr > m_vecLocalVars;
    std::vector< ObjPtr > m_vecTempVars;

    std::vector< ObjPtr > m_vecUsings;
    std::vector< ObjPtr > m_vecMethods;
    std::vector< ObjPtr > m_vecProperties;

    CStPouDeclNode() : super()
    {}

    bool IsSymbolResolved() const override;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Program declaration
 */
struct CStProgramDecl : public CStPouDeclNode
{
    typedef CStPouDeclNode super;

    std::vector< ObjPtr > m_vecAccessVars;

    CStProgramDecl() : super()
    {
        m_ePouType = ptProgram;
        SetClassId( clsid( CStProgramDecl ) );
    }

    virtual std::string GetNodeInfo() const override;
};

class CStInterfaceDecl;
/**
 * @brief Function block declaration
 */
struct CStClassDecl : public CStPouDeclNode
{
    typedef CStPouDeclNode super;



    // the resolved base type node for m_strExtends, cached on
    // the first member lookup; empty while unresolved

    std::map< std::string, CStInterfaceDecl* > m_mapImplements;

    CStClassDecl() : super()
    {
        m_ePouType = ptClass;
        SetClassId( clsid( CStClassDecl ) );
    }

    gint32 LookupMember( CStParseContext* pCtx,
        const stdstr& strName, ObjPtr& pMemberType ) override;

    bool IsSymbolResolved() const override;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Function declaration
 */
struct CStFunctionDecl : public CStPouDeclNode
{
    typedef CStPouDeclNode super;

    CStFunctionDecl() : super()
    { SetClassId( clsid( CStFunctionDecl ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Method declaration within function block
 */
struct CStPropertyDecl : public CStPouDeclNode
{
    typedef CStPouDeclNode super;

    enumVarAccessType m_eAccessType;
    bool m_bOverride = false;
    CStPropertyDecl* m_pPeer = nullptr;

    CStPropertyDecl() : super(),
        m_eAccessType(vaPublic)
    { SetClassId( clsid( CStPropertyDecl ) ); }

    virtual std::string GetNodeInfo() const override;
    bool IsSymbolResolved() const override;
    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;
    inline const CStPropertyDecl* GetPeer() const
    { return m_pPeer; }
    inline CStPropertyDecl* GetPeer()
    { return m_pPeer; }

    bool IsGetter() const;
};

struct CStMethodDecl : public CStPropertyDecl
{
    typedef CStPropertyDecl super;

    CStMethodDecl() : super()
    { SetClassId( clsid( CStMethodDecl ) ); }

    virtual std::string GetNodeInfo() const override;
    bool IsSymbolResolved() const override;
    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;
};

struct CStFunctionBlockDecl : public CStClassDecl
{
    typedef CStClassDecl super;

    // Alias for compatibility with astfactory.h
    typedef enumModifier enumFbModifier;

    CStFunctionBlockDecl() : super()
    {
        m_ePouType = ptFunctionBlock;
        SetClassId( clsid( CStFunctionBlockDecl ) );
    }
    bool IsSymbolResolved() const override;
    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind ) override;
};
// ============================================================================
// Other Declaration Nodes
// ============================================================================

/**
 * @brief Namespace declaration
 * 
 * Represents both named namespaces and global scope boundary.
 * When m_strName is empty, this node represents the global scope,
 * which can be used to explicitly mark the boundary between global
 * declarations and backend-specific constructs.
 */
struct CStScopeNodeDecl : public CStAstNodeBase
{
    typedef CStAstNodeBase super;
    CStSymbol* m_pSymbol = nullptr;

    CStScopeNodeDecl() : super()
    {}
};

struct CStNamespaceDecl : public CStScopeNodeDecl
{
    typedef CStScopeNodeDecl super;

    // array of namespace elements
    std::vector< ObjPtr > m_vecnse;

    CStNamespaceDecl() : super()
    { SetClassId( clsid( CStNamespaceDecl ) ); }

    gint32 ResolveUsingNs( void* pCtx );

    static ObjPtr ResolvePath(
        const std::vector<std::string>& vecNames,
        void* pCtx );

    /**
     * @brief Check if this is the global scope boundary
     * @return true if m_strName is empty (global scope)
     */
    bool IsGlobalScope() const;

    /**
     * @brief Check if this is a named namespace
     * @return true if m_strName is not empty
     */
    bool IsNamedNamespace() const;

    virtual std::string GetNodeInfo() const override;
};


struct CStPropertyPrototype : public CStPouDeclNode
{
    typedef CStPouDeclNode super;

    CStPropertyPrototype* m_pPeer = nullptr;
    CStPropertyPrototype() : super()
    { SetClassId( clsid( CStPropertyPrototype ) ); }
    bool IsSymbolResolved() const;
    gint32 ResolveSymbol( void* pctx,
        enumSymKind iSymKind ) override;

    inline const CStPropertyPrototype* GetPeer() const
    { return m_pPeer; }
    inline CStPropertyPrototype* GetPeer()
    { return m_pPeer; }

    bool IsGetter() const;

    virtual std::string GetNodeInfo() const override;
};

struct CStMethodPrototype : public CStPropertyPrototype
{
    typedef CStPropertyPrototype super;

    CStMethodPrototype() : super()
    { SetClassId( clsid( CStMethodPrototype ) ); }

    bool IsSymbolResolved() const;
    gint32 ResolveSymbol( void* pctx,
        enumSymKind iSymKind ) override;

    virtual std::string GetNodeInfo() const override;
};
/**
 * @brief Interface declaration
 */
struct CStInterfaceDecl : public CStPouDeclNode
{
    typedef CStPouDeclNode super;

    std::map< stdstr, ObjPtr > m_mapExtends;
    CStInterfaceDecl() : super()
    { SetClassId( clsid( CStInterfaceDecl ) ); }

    gint32 LookupMember( CStParseContext* pCtx,
        const stdstr& strName, ObjPtr& pType ) override;

    bool IsSymbolResolved() const override;

    gint32 ResolveSymbol( void* pctx,
        enumSymKind iSymKind ) override;

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Variable configuration declaration
 */
struct CStVarConfigDecl : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    // Instance configuration
    struct CInstanceConfig
    {
        std::string m_strPath;
        ObjPtr m_pValue;
    };

    std::string m_strInstancePath;
    HANDLE m_hType;
    std::vector< CInstanceConfig > m_vecConfigs;

    CStVarConfigDecl() : super()
    { SetClassId( clsid( CStVarConfigDecl ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Task configuration node
 *
 * Represents a task configuration in IEC 61131-3, e.g.:
 * TASK MyTask (SINGLE := x, INTERVAL := t#100ms, PRIORITY := 3);
 */
struct CStTaskConfigNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::string m_strTaskName;
    ObjPtr m_pSingle;    // optional SINGLE := data_source
    ObjPtr m_pInterval;  // optional INTERVAL := data_source
    ObjPtr m_pPriority;  // required PRIORITY := int_type

    CStTaskConfigNode() : super()
    { SetClassId( clsid( CStTaskConfigNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Task configuration list node (parser accumulator)
 *
 * Collects task configurations inside a resource declaration.
 */
struct CStTaskConfigListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecTasks;

    CStTaskConfigListNode() : super()
    { SetClassId( clsid( CStTaskConfigListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Using directive
 */
struct CStUsingDirective : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    using NS_ELEM =
        std::pair< std::string, ObjPtr >;
    std::vector< NS_ELEM > m_vecNamespaces;

    CStUsingDirective() : super()
    { SetClassId( clsid( CStUsingDirective ) ); }

    bool AddNamespace(
        const std::string& strns,
        ObjPtr pSym ) 
    {
        if( strns.empty() )
            return false;
        auto& vec = m_vecNamespaces;
        auto itr = std::find_if(
            vec.begin(), vec.end(),
            [ strns ]( const NS_ELEM& elem){
                return elem.first == strns;
            });
        if( itr != vec.end() )
            return false;
        vec.push_back( {strns, pSym} );
        return true;
    }
    bool UpdateSymbol(
        const std::string& strns,
        ObjPtr pSym ) 
    {
        if( strns.empty() )
            return false;
        auto& vec = m_vecNamespaces;
        auto itr = std::find_if(
            vec.begin(), vec.end(),
            [ strns, pSym ]( const NS_ELEM& elem){
                return elem.first == strns;
            });
        if( itr == vec.end() )
            return false;
        itr->second = pSym;
        return true;
    }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Access declaration node
 *
 * Represents an access declaration in IEC 61131-3:
 * id : access_path : type_spec [READ_ONLY | READ_WRITE]
 */
struct CStAccessDeclNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::string m_strId;        // The identifier being declared
    ObjPtr m_pAccessPath;       // The access path (instance_path)
    ObjPtr m_pTypeSpec;        // The type specification
    bool m_bReadOnly;          // true if READ_ONLY, false if READ_WRITE

    CStAccessDeclNode() : super(), m_bReadOnly( false )
    { SetClassId( clsid( CStAccessDeclNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Access declaration list node (parser accumulator)
 *
 * Collects access declarations inside an access declaration block.
 */
struct CStAccessDeclListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecAccessDecls;

    CStAccessDeclListNode() : super()
    { SetClassId( clsid( CStAccessDeclListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Access declarations wrapper node
 *
 * Wraps the access declarations in VAR_ACCESS ... END_VAR block.
 * Can be empty or contain a list of access declarations.
 */
struct CStAccessDeclsNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    ObjPtr m_pAccessDeclList;  // CStAccessDeclListNode or empty

    CStAccessDeclsNode() : super()
    { SetClassId( clsid( CStAccessDeclsNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Global variable declaration list node (parser accumulator)
 *
 * Collects global variable declarations.
 */
struct CStGlobalVarDeclsNode :
    public CStAstNodeBase
{
    typedef CStAstNodeBase super;
    
    CStScope* m_pScope = nullptr;
    std::vector< ObjPtr > m_vecGlobalVars;

    bool m_bInternal = false;
    bool m_bRetain = false;
    bool m_bConstant = false;

    CStGlobalVarDeclsNode() : super()
    { SetClassId( clsid( CStGlobalVarDeclsNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Configuration declaration node
 *
 * Represents a configuration declaration in IEC 61131-3:
 * CONFIGURATION config_name
 *     global_vars
 *     resource_section
 *     access_declarations
 *     config_init
 * END_CONFIGURATION
 */
struct CStConfigDeclNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::string m_strConfigName;
    ObjPtr m_pGlobalVars;      // global_var_decls_opt_list
    ObjPtr m_pResourceSection; // resource_section
    ObjPtr m_pAccessDecls;    // access_decls_opt
    ObjPtr m_pConfigInit;     // config_init_opt

    CStConfigDeclNode() : super()
    { SetClassId( clsid( CStConfigDeclNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Declarations list node (parser accumulator)
 *
 * Collects top-level declarations: namespace_elements, config_declaration,
 * and access_declarations.
 */
struct CStDeclsNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecDecls;

    CStDeclsNode() : super()
    { SetClassId( clsid( CStDeclsNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Single resource declaration node
 *
 * Represents a single resource declaration in IEC 61131-3:
 * Contains task configurations and program configurations.
 */
struct CStSingleResourceDeclNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    ObjPtr m_pTaskList;   // task_config_list
    ObjPtr m_pProgList;   // prog_config_list

    CStSingleResourceDeclNode() : super()
    { SetClassId( clsid( CStSingleResourceDeclNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Resource declaration node
 *
 * Represents a resource declaration in IEC 61131-3:
 * RESOURCE resource_name ON resource_type
 *     ... task_config_list, prog_config_list
 * END_RESOURCE
 */
struct CStResourceDeclNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::string m_strResourceName;
    std::string m_strResourceType;  // from TOK_ID after TOK_ON
    ObjPtr m_pGlobalVars;  // global_var_decls_opt_list
    ObjPtr m_pSingleResource;  // single_resource_decl

    CStResourceDeclNode() : super()
    { SetClassId( clsid( CStResourceDeclNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Resource declaration list node (parser accumulator)
 *
 * Collects multiple resource declarations.
 */
struct CStResourceDeclListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecResources;

    CStResourceDeclListNode() : super()
    { SetClassId( clsid( CStResourceDeclListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Resource section node
 *
 * Represents a resource section in IEC 61131-3 configuration.
 * Can contain either a single resource or a list of resources.
 */
struct CStResourceSectionNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    enum enumResourceType {
        rtSingle,
        rtList
    };

    enumResourceType m_eType;
    ObjPtr m_pContent;  // Either single resource or list of resources

    CStResourceSectionNode() : super(), m_eType( rtSingle )
    { SetClassId( clsid( CStResourceSectionNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

// ============================================================================
// Root Node
// ============================================================================

/**
 * @brief Initial value node - wraps initial values with explicit type tag
 *
 * This node provides a uniform way to represent initial values with
 * explicit type information, making the AST backend-neutral for both
 * C++ and WASM code generation.
 */
struct CStInitialValueNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    enum enumInitType {
        initExpression,  // Simple expression: x := 10;
        initArray,       // Array initializer: arr := [1, 2, 3];
        initStruct       // Struct initializer: s := (a := 1, b := 2);
    };

    enumInitType m_eInitType;
    ObjPtr m_pValue;  // Expression, CStArrayInitNode, or CStStructInitNode

    CStInitialValueNode() : super(),
        m_eInitType( initExpression )
    { SetClassId( clsid( CStInitialValueNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Array initialization node
 */
struct CStArrayInitNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecValues;

    CStArrayInitNode() : super()
    { SetClassId( clsid( CStArrayInitNode ) ); }

    bool IsSymbolResolved() const;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind );

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Repeated array element, e.g. '3(5)' in [ 1, 3(5), 2 ]
 *
 * The repetition is kept unexpanded: expanding '10000(5)' at parse
 * time would create 10000 AST entries. The semantic phase expands
 * the node when it materializes the runtime initial values. Nested
 * repetitions never occur: the parser multiplies the counts, e.g.
 * 3(5("h")) becomes 15("h"), since neither the C++ nor the wasm
 * translator cares about the nesting. This node is an element of
 * CStArrayInitNode::m_vecValues.
 */
struct CStArrayRepeatNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    gint32 m_iCount;    // repeat count, from TOK_NUMBER
    ObjPtr m_pElement;  // the repeated element: an initial value
                        // expression

    CStArrayRepeatNode() : super(),
        m_iCount( 0 )
    { SetClassId( clsid( CStArrayRepeatNode ) ); }

    bool IsSymbolResolved() const;

    gint32 ResolveSymbol(
        void* pctx, enumSymKind iKind );

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Struct initialization node
 */
struct CStStructInitNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    MemberInit m_vecElemInits;
    CStStructInitNode() : super()
    { SetClassId( clsid( CStStructInitNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Identifier list node
 */
struct CStIdentifierListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< std::string > m_vecIdentifiers;

    CStIdentifierListNode() : super()
    { SetClassId( clsid( CStIdentifierListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Transient accumulator for var_declarations
 *
 * Collects the variable declarations of the VAR...END_VAR blocks of
 * a POU. Each CStVarDeclNode in the list carries its category
 * (input, output, ...) applied at block level, so the consumers can
 * split the list into the input/output/local/temp vectors of the
 * POU declaration.
 */
struct CStVarDeclListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecVarDecls;

    CStVarDeclListNode() : super()
    { SetClassId( clsid( CStVarDeclListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Transient accumulator for var_config_declaration
 *
 * Collects the instance-specific configurations inside
 * 'VAR_CONFIG ... END_VAR'. Each entry is a CStVarConfigDecl.
 * The var_config_declaration rule consumes this list and
 * attaches it to the program/function block.
 */
struct CStVarConfigListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecConfigs;

    CStVarConfigListNode() : super()
    { SetClassId( clsid( CStVarConfigListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Program configuration node
 *
 * Represents a program configuration in IEC 61131-3, e.g.:
 * PROGRAM MainProg WITH MyTask : PLC_PRG(x := y, a := b);
 */
struct CStProgConfigNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::string m_strProgName;
    enum {
        retainNone,
        retainRetain,
        retainNonRetain
    } m_eRetain;
    std::string m_strTaskName;  // optional WITH taskname
    ObjPtr m_pProgType;  // instance_path for program type
    std::vector< ObjPtr > m_vecParams;  // fb_task or prog_cnxn params

    CStProgConfigNode() : super(), m_eRetain(retainNone)
    { SetClassId( clsid( CStProgConfigNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief FB Task node
 *
 * Represents a function block task reference in a PROGRAM configuration,
 * e.g., 'fbInstance' in 'PROGRAM Main : PLC_PRG(fbInstance)'.
 * Can include pointer indicators (^, ^^).
 */
struct CStFbTaskNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    ObjPtr m_pInstancePath;  // The instance path (identifier or member access)
    guint32 m_iCaretCount;   // Number of pointer indicators (^)

    CStFbTaskNode() : super(), m_iCaretCount( 0 )
    { SetClassId( clsid( CStFbTaskNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Program Connection node
 *
 * Represents a program connection in a PROGRAM configuration,
 * e.g., 'input1 := sensor1 OUTPUT_ASSIGN actuator1'.
 */
struct CStProgCnxnNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    ObjPtr m_pInputVar;    // symbolic_var (e.g., input1)
    ObjPtr m_pExpression;  // full_expression (e.g., sensor1)
    ObjPtr m_pOutputSink;  // data_sink (e.g., actuator1)

    CStProgCnxnNode() : super()
    { SetClassId( clsid( CStProgCnxnNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Program configuration element node
 *
 * Wraps either an fb_task (function block instance) or prog_cnxn
 * (program connection) within a PROGRAM configuration.
 */
struct CStProgConfElemNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    enum enumElemType {
        elemFbTask,   // fb_task: instance_path
        elemProgCnxn  // prog_cnxn: symbolic_var := expr OUTPUT_ASSIGN data_sink
    };

    enumElemType m_eType;
    ObjPtr m_pContent;  // Either fb_task (instance_path) or prog_cnxn (expr)

    CStProgConfElemNode() : super(), m_eType( elemFbTask )
    { SetClassId( clsid( CStProgConfElemNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Transient accumulator for prog_config_list
 *
 * Collects program configurations inside a resource declaration.
 */
struct CStProgConfigListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecProgs;

    CStProgConfigListNode() : super()
    { SetClassId( clsid( CStProgConfigListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Transient accumulator for method_declaration_list
 */
struct CStMethodDeclListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecMethods;

    CStMethodDeclListNode() : super()
    { SetClassId( clsid( CStMethodDeclListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief CASE branch list node (parser accumulator)
 *
 * Collects the case_element branches of a CASE statement. Each element
 * carries its selector labels (already converted to
 * CStCaseStmt::CSelectRange) and the statements of that branch. The
 * list is consumed by case_statement and does not appear in the final
 * AST.
 */
struct CStCaseBranchListNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< CStCaseStmt::CCaseBranch > m_vecBranches;

    CStCaseBranchListNode() : super()
    { SetClassId( clsid( CStCaseBranchListNode ) ); }

    virtual std::string GetNodeInfo() const override;
};

/**
 * @brief Root node for the entire AST
 *
 * The root node contains all top-level declarations and provides
 * access to the global namespace scope for absolute path resolution.
 */
struct CStRootNode : public CStAstNodeBase
{
    typedef CStAstNodeBase super;

    std::vector< ObjPtr > m_vecChildren;
    std::vector< ObjPtr > m_vecDeclarations;

    CStRootNode() : super()
    { SetClassId( clsid( CStRootNode ) ); }

    /**
     * @brief Get the global namespace scope for absolute path resolution
     * 
     * Returns a virtual namespace node with empty name that contains
     * all top-level declarations. This node is used as the starting
     * point when resolving absolute paths like '::abc'.
     * 
     * The returned node is a child of the root but not part of
     * m_vecDeclarations to avoid duplication in code generation.
     * 
     * @return ObjPtr pointing to CStNamespaceDecl with empty name
     */
    ObjPtr GetGlobalScope() const;

    /**
     * @brief Get debug info about this node
     *
     * Returns a string representation of the node for debugging purposes.
     * This is NOT meant to produce valid ST code - use the code generator
     * for that purpose.
     *
     * @return std::string with debug information
     */
    std::string GetNodeInfo() const;
};

template <typename T> struct AstTraits;
#define REGISTER_AST_NODE( __classname__ ) \
    template <> struct AstTraits<__classname__> { \
        static const EnumSTParserClsid id = Clsid_ ## __classname__; \
    };

// Register all AST node classes
REGISTER_AST_NODE( CStLiteralExpr );
REGISTER_AST_NODE( CStIdentifierExpr );
REGISTER_AST_NODE( CStDirectAddressNode );
REGISTER_AST_NODE( CStBinaryExpr );
REGISTER_AST_NODE( CStUnaryExpr );
REGISTER_AST_NODE( CStCallExpr );
REGISTER_AST_NODE( CStArgListNode );
REGISTER_AST_NODE( CStSubscriptList );
REGISTER_AST_NODE( CStMemberAccessExpr );
REGISTER_AST_NODE( CStInvocationExpr );
REGISTER_AST_NODE( CStDereferenceExpr );
REGISTER_AST_NODE( CStPointerMemberExpr );
REGISTER_AST_NODE( CStLValueNode );
REGISTER_AST_NODE( CStLValueExtNode );
REGISTER_AST_NODE( CStInstancePathNode );
REGISTER_AST_NODE( CStExpressionNode );
REGISTER_AST_NODE( CStSubrangeNode );
REGISTER_AST_NODE( CStSubrangeListNode );
REGISTER_AST_NODE( CStSubrangeTypeDeclNode );
REGISTER_AST_NODE( CStStmtListNode );
REGISTER_AST_NODE( CStIfBranchListNode );
REGISTER_AST_NODE( CStConstValueNode );
REGISTER_AST_NODE( CStArrayTypeDeclNode )
REGISTER_AST_NODE( CStStructTypeDeclNode );
REGISTER_AST_NODE( CStEnumValueRef );
REGISTER_AST_NODE( CStNamedvalValueRef );
REGISTER_AST_NODE( CStAmbiguousValueRef );
REGISTER_AST_NODE( CStSymbolicVariableRef );
REGISTER_AST_NODE( CStDataTypeDeclNode );
REGISTER_AST_NODE( CStTypeDeclNode );
REGISTER_AST_NODE( CStTypeDefinitionBlockNode );
REGISTER_AST_NODE( CStPointerTypeNode );
REGISTER_AST_NODE( CStReferenceTypeNode );
REGISTER_AST_NODE( CStDerivedTypeNode );
REGISTER_AST_NODE( CStVarDeclNode );
REGISTER_AST_NODE( CStAssignStmt );
REGISTER_AST_NODE( CStCallStmt );
REGISTER_AST_NODE( CStIfStmt );
REGISTER_AST_NODE( CStForStmt );
REGISTER_AST_NODE( CStWhileStmt );
REGISTER_AST_NODE( CStRepeatStmt );
REGISTER_AST_NODE( CStCaseStmt );
REGISTER_AST_NODE( CStPragmaStmt );
REGISTER_AST_NODE( CStProgramDecl );
REGISTER_AST_NODE( CStFunctionBlockDecl );
REGISTER_AST_NODE( CStClassDecl );
REGISTER_AST_NODE( CStFunctionDecl );
REGISTER_AST_NODE( CStMethodDecl );
REGISTER_AST_NODE( CStPropertyDecl );
REGISTER_AST_NODE( CStPropertyPrototype );
REGISTER_AST_NODE( CStMethodPrototype );
REGISTER_AST_NODE( CStNamespaceDecl );
REGISTER_AST_NODE( CStInterfaceDecl );
REGISTER_AST_NODE( CStVarConfigDecl );
REGISTER_AST_NODE( CStTaskConfigNode );
REGISTER_AST_NODE( CStTaskConfigListNode );
REGISTER_AST_NODE( CStUsingDirective );
REGISTER_AST_NODE( CStAccessDeclNode );
REGISTER_AST_NODE( CStAccessDeclListNode );
REGISTER_AST_NODE( CStAccessDeclsNode );
REGISTER_AST_NODE( CStGlobalVarDeclsNode );
REGISTER_AST_NODE( CStConfigDeclNode );
REGISTER_AST_NODE( CStDeclsNode );
REGISTER_AST_NODE( CStSingleResourceDeclNode );
REGISTER_AST_NODE( CStResourceDeclNode );
REGISTER_AST_NODE( CStResourceDeclListNode );
REGISTER_AST_NODE( CStResourceSectionNode );
REGISTER_AST_NODE( CStInitialValueNode );
REGISTER_AST_NODE( CStArrayInitNode );
REGISTER_AST_NODE( CStArrayRepeatNode );
REGISTER_AST_NODE( CStStructInitNode );
REGISTER_AST_NODE( CStIdentifierListNode );
REGISTER_AST_NODE( CStVarDeclListNode );
REGISTER_AST_NODE( CStMethodDeclListNode );
REGISTER_AST_NODE( CStCaseBranchListNode );
REGISTER_AST_NODE( CStVarConfigListNode );
REGISTER_AST_NODE( CStProgConfigListNode );
REGISTER_AST_NODE( CStProgConfigNode );
REGISTER_AST_NODE( CStFbTaskNode );
REGISTER_AST_NODE( CStProgCnxnNode );
REGISTER_AST_NODE( CStProgConfElemNode );
REGISTER_AST_NODE( CStRootNode );

} // namespace rpcf
