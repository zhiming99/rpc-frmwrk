/*
 * =====================================================================================
 *
 *       Filename:  stparser.g4
 *
 *    Description:  The grammar parser for Structured Text Language (IEC 61131-3)
 *
 *        Version:  1.0
 *        Created:  09/10/2026 12:00:00 PM
 *       Revision:  none
 *       Compiler:  antlr4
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

parser grammar stparser;

options { tokenVocab=stlexer; }

// ============================================================
// Parser member functions - semantic predicates
// ============================================================

@parser::members {
    // Semantic predicates for var_decl_init_set disambiguation
    virtual bool IsSimpleType() { return true; }
    virtual bool IsArrayType() { return true; }
    virtual bool IsStructType() { return true; }
    virtual bool IsFBType() { return true; }
    virtual bool IsInterfaceType() { return true; }
    virtual bool IsAmbiguousType() { return true; }

    // Semantic predicates for var_decl_init_simple_set disambiguation
    virtual bool IsSimpleSpec() { return true; }
    virtual bool IsSubrangeSpec() { return true; }
    virtual bool IsRefSpec() { return true; }
    virtual bool IsStringSpec() { return true; }
    virtual bool IsAmbiguousSpec() { return true; }

    virtual bool IsElemTypeName() { return true; }
    virtual bool IsSimpleTypeAccess() { return false; }

    virtual bool IsStdFuncName() { return false; }
    virtual bool IsStdFbName() { return false; }

}

@parser::context {
#include "rpc.h"
#include "stbase.h"
//#include "astnodes.h"
//#include "stsymtab.h"
using namespace rpcf;
#define GET_PARSER() static_cast< CStParser* >( this )
}

// ============================================================
// Start Point
// ============================================================

start_point
    : decls
    ; 

// ============================================================
// Declarations
// ============================================================

decls
    : decl_set+
    ;

decl_set
    : namespace_element
    | config_decl
    | access_decl
    | ( ud = using_directive 
        {
            auto pParser = GET_PARSER();
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;
            auto pGlobal = ost.GetGlobalScope();

            CStScope* pScope = pGlobal;
            USINGS_ARR vecUsings = { $ud.pNode };
            pScope->PushUsingArr( vecUsings );

            auto pSym = pGlobal->m_pSymbol;
            auto pNode = GetStObj( pSym->m_hDeclNode );
            auto pnsd = ( CStNamespaceDecl* )pNode;
            if( pnsd )
            {
                std::string strFullPath =
                    GetReconstructedText(
                        $ud.ctx, _input, 1, 1 );
                DebugPrint( $ud.start->getLine(),
                    "haha, added namespaces references to "
                    "global namespace: %s",
                    strFullPath.c_str() );
                auto ret = pnsd->ResolveUsingNs( pCtx );
                if( ERROR( ret ) )
                {
                    ost.AddUnsolved( pNode,
                    ([]( ObjPtr& pObj, void* pctx )->gint32
                    {
                        CStNamespaceDecl* pnsd = pObj;
                        return pnsd->ResolveUsingNs( pctx );
                    }));
                }
            }
        })
    | TOK_PRAGMA
    ;

// ============================================================
// Namespace
// ============================================================

namespace_element
    : global_var_decls
    | data_type_decl
    | func_decl
    | prog_decl
    | fb_decl
    | class_decl
    | interface_decl
    | namespace_decl
    ;

namespace_elements
    : namespace_element+
    ;

namespace_name
    : identifier
    ;

namespace_decl
    : TOK_NAMESPACE opt_internal
        first=namespace_name ( TOK_DOT rest+=namespace_name )*
        {{
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            auto ret = pCtx->DeclareNamespace(
                $first.text, $rest );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $first.start,
                    "Declare namespace failed:'%s'(%d).",
                    $first.text.c_str(), ret );
            }
        }}
        (uds = using_directive_list
        {{
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            std::string strNsName;
            if( $rest.size() )
                strNsName = $rest.back()->getText();
            else
                strNsName = $first.text;
            auto pScope =
                pCtx->m_oSymTab.GetCurrentScope();

            auto& pSym = pScope->m_pSymbol;
            if( pSym->m_strName != strNsName )
            {
                pCtx->LogError( $first.start,
                    "wrong scope name:'%s'",
                    $first.text.c_str() );
            }
            else
            {
                pScope->PushUsingArr( $uds.vecUsings );
            }
        }})?
        namespace_elements
        TOK_END_NAMESPACE
        {{ 
            int lineno = 
                $TOK_END_NAMESPACE->getLine();
            DebugPrint( 0, "Current line %d", lineno);
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            auto ost = pCtx->m_oSymTab;
            auto pScope = ost.GetCurrentScope();
            auto& pSym = pScope->m_pSymbol;
            pSym->SetTokens(
                $TOK_NAMESPACE, $TOK_END_NAMESPACE );
            CStNamespaceDecl* pnsd =
                GetStObj( pSym->m_hDeclNode );
            auto ret = pnsd->ResolveUsingNs( pCtx );
            if( ERROR( ret ) )
            {
                ost.AddUnsolved( ObjPtr( pnsd ),
                ([]( ObjPtr& pObj, void* pctx )->gint32
                {
                    CStNamespaceDecl* pnsd = pObj;
                    return pnsd->ResolveUsingNs( pctx );
                }));
            }
            pCtx->LeaveNamespace( $first.text, $rest );
        }}
    ;

namespace_global_name
    :TOK_UNDERSCORE
    ;

namespace_hierarchy
    : namespace_global_name  ( TOK_DOT namespace_name )*
    | namespace_name ( TOK_DOT namespace_name )*
    ;

// ============================================================
// Configuration
// ============================================================

config_name
    : identifier
    ;

config_decl
    : TOK_CONFIGURATION config_name
      global_var_decls?
      resource_decl
      opt_access_decls
      opt_config_init
      TOK_END_CONFIGURATION
    ;

resource_decl
    : single_resource_decl
    | resource_decl_list
    ;

resource_decl_list
    : resource_declaration+
    ;

resource_declaration
    : TOK_RESOURCE identifier TOK_ON identifier
      global_var_decls?
      single_resource_decl
      TOK_END_RESOURCE
    ;

single_resource_decl
    : resource_body
    ;

resource_body
    : ( task_config semicolons )*
    ( prog_config semicolons )+
    ;

// ============================================================
// Task Configuration
// ============================================================

task_configuration_list
    : task_config*
    ;

task_config
    : TOK_TASK identifier task_init
    ;

task_init
    : TOK_LPAREN opt_single_init opt_interval_init priority_init TOK_RPAREN
    ;

opt_single_init
    : /* empty */
    | TOK_SINGLE TOK_ASSIGN data_source TOK_COMMA
    ;

opt_interval_init
    : /* empty */
    | TOK_INTERVAL TOK_ASSIGN data_source TOK_COMMA
    ;

priority_init
    : TOK_PRIORITY TOK_ASSIGN TOK_INT
    ;

// ============================================================
// Program Configuration
// ============================================================

prog_config
    : TOK_PROGRAM 
      retain?
      prog_name
      opt_with_task
      prog_type_access
      prog_conf_elems?
    ;

prog_conf_elems
    : TOK_LPAREN prog_conf_elem_list TOK_RPAREN
    ;

prog_conf_elem_list
    : prog_conf_elem ( TOK_COMMA prog_conf_elem)*
    ;

prog_conf_elem
    : fb_task
    | prog_cnxn
    ;

fb_task: fb_instance_name TOK_WITH identifier
    ;

opt_with_task
    : (TOK_WITH identifier)? TOK_COLON
    ;

prog_type_access
    : instance_path? prog_type_name
    ;

prog_cnxn
    : symbolic_variable TOK_ASSIGN prog_data_source
    | symbolic_variable TOK_OUTPUT_ASSIGN data_sink
    ;

prog_data_source
    : constant
    | enum_value
    | namedval_value
    | global_var_access
    | direct_variable
    ;
    

// ============================================================
// Data Source/Sink
// ============================================================

data_sink
    : global_var_access | direct_variable
    ;

data_source
    : constant
    | global_var_access
    | prog_output_access
    | direct_variable
    ;

tokid_dot
    : identifier TOK_DOT
    ;

opt_tokid_dot
    : /* empty */
    | tokid_dot
    ;

opt_dot_tokid
    : /* empty */
    | dot_tokid
    ;

dot_tokid
    : identifier TOK_DOT
    ;

// ============================================================
// Variable Access
// ============================================================

global_var_access
    : ( resource_name TOK_DOT )? global_var_name ( TOK_DOT struct_elem_name  )?
    ;

symbolic_variable returns [ ObjPtr pExpr ]
    : ( has_this=this_notation | sn=super_notation | nh=namespace_hierarchy TOK_DOT )?
    va = var_access_and_multi_elem
    {
        auto psvr = ( CStSymbolicVariableRef*)$va.pExpr;
        if( $has_this.ctx )
            psvr->m_bThis = true;
        if( $sn.ctx )
            psvr->m_bSuper = true;
        if( $nh.ctx )
            psvr->m_strQualified = $nh.ctx->getText();
        $pExpr = $va.pExpr;
    }
    | iv=invocation cl=caret_list? melc=multi_elem_chain?
    {{
        auto psvr = ( CStSymbolicVariableRef*)$iv.pSymVar;

        if( $cl.ctx )
            psvr->m_iRefRank = $cl.iCount;

        auto& vecElems = psvr->m_vecMultiElemChain;
        if( $melc.ctx && !$melc.pvecMec.IsEmpty() )
        {
            auto& vecnes =
                ( *ObjVecPtr( $melc.pvecMec ))();
            vecElems = vecnes;
            if( vecnes.size() )
            {
                CStAstNodeBase* p = vecnes[ 0 ];
                p->SetParent( psvr );
            }
        }
        $pExpr = $iv.pSymVar;
    }}
    ;

var_access_and_multi_elem returns [ ObjPtr pExpr ]
    // equivalent to the spec's rule
    // ( var_access | multi_elem_var )
    : va=var_access melc=multi_elem_chain?
    {
        auto psvr = ( CStSymbolicVariableRef*)$va.pExpr;
        if( $melc.ctx && !$melc.pvecMec.IsEmpty() )
        {
            psvr->m_vecMultiElemChain =
                ( *ObjVecPtr( $melc.pvecMec ))();
            auto& vecElems = psvr->m_vecMultiElemChain;
            if( vecElems.size() )
            {
                CStAstNodeBase* p = vecElems[ 0 ];
                p->SetParent( psvr );
            }
        }
        $pExpr = $va.pExpr;
    }
    ;

var_access returns [ObjPtr pExpr]
    : ref_deref
    { $pExpr = $ref_deref.pExpr; }
    | variable_name
    {
        ObjPtr pObj;
        pObj.NewObj( clsid( CStSymbolicVariableRef ) );
        auto psv = ( CStSymbolicVariableRef* )pObj;
        psv->m_strVarName =
            $variable_name.ctx->getText();
        RegStObj( pObj );
        $pExpr = pObj;
    }
    ;

variable_name
    : identifier
    ;

keywords_var_name
    : keywords
    ;

multi_elem_chain returns [ ObjPtr pvecMec ]
    : me+= multi_elem_item+
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        ObjVecPtr pvecMec( true );
        auto& vecMec = ( *pvecMec )();
        for( auto* pe : $me )
        {
            if( pe != nullptr && !pe->pItem.IsEmpty() )
                vecMec.push_back( pe->pItem );
        }
        $pvecMec = pvecMec;
        gint32 ret = 0;
        if( vecMec.size() >= 2 )
        {
            auto next = vecMec.begin() + 1;
            auto prev = vecMec.end();
            do{
                ObjPtr& p1 = *next;
                ObjPtr& p0 = *prev; 
                // merge the invocation spanning two
                // elemenents
                if( p0->GetClsid() !=
                    clsid( CStMemberAccessExpr ) )
                {
                    prev++;
                    next++;
                    continue;
                }
                if( p1->GetClsid() != 
                    clsid( CStInvocationExpr ) )
                {
                    prev++;
                    next++;
                    continue;
                }
                CStInvocationExpr* pinv = p1;
                CStMemberAccessExpr* pmem = p0;
                if( pmem->m_iRefRank )
                {
                    ret = -EINVAL;
                    pCtx->LogError( pmem->m_pStart,
                        "invalid dereference opeartor" );
                }
                pinv->m_strMethod = pmem->m_strMember;
                pinv->SetTokens(
                    pmem->m_pStart, pinv->m_pStop );

                next=prev=vecMec.erase( prev );
                if( std::distance( prev,
                    vecMec.end() ) <= 2 )
                    break;

                next += 2;
                prev += 1;

            }while( next != vecMec.end() );
        }

        if( SUCCEEDED( ret ) )
        {
            for( auto itr = vecMec.rbegin();
                itr != vecMec.rend(); itr++ )
            {
                if( itr + 1 != vecMec.rend() )
                {
                    CStAstNodeBase* pChild = *itr;
                    CStAstNodeBase* pParent = *(itr+1);
                    pChild->SetParent( pParent );
                }
            }
        }
    }}
    ;

multi_elem_item returns [ ObjPtr pItem ]
    : sl=subscript_list cl=caret_list?
    {
        // IEC extension: added optional
        // caret_list to support array of
        // references
        // returns an ObjVecPtr
        $pItem = $sl.pExprList;
        auto pItem = ( CStSubscriptList* )$pItem;
        if( $cl.ctx )
        {
            pItem->m_iRefRank = $cl.iCount;
            pItem->SetTokens( $sl.start, $cl.stop );
        }
        else
        {
            pItem->SetTokens(
                $sl.start, $sl.stop );
        }
    }
    | sv=struct_variable
    {
        // returns a CStSymbolicVariableRef
        $pItem = $sv.pExpr;
    }
    | pl=param_list cl=caret_list?
    {
        // IEC extension for chained method_call
        $pItem.NewObj( clsid( CStInvocationExpr ) );
        auto pinv = ( CStInvocationExpr* )$pItem;
        if( $cl.ctx )
        {
            pinv->m_iRefRank = $cl.iCount;
            pinv->SetTokens( $pl.start, $cl.stop );
        }
        else
        {
            pinv->SetTokens( $pl.start, $pl.stop );
        }
        pinv->m_pParamList = $pl.pParamList;
        ObjVecPtr pvecObjs( $pl.pParamList );
        auto& vecParams = ( *pvecObjs )();
        for( auto& elem : vecParams )
        {
            CParamList oParams(
                ( IConfigDb* )elem);
            ObjPtr pObj;
            // extract the parameter object
            oParams.GetObjPtr( 1, pObj );
            CStAstNodeBase* pNode = pObj;
            if( !pObj.IsEmpty() && pNode )
                pNode->SetParent( pinv );
        }
    }
    ;

/* unreachable rule */
method_call returns [ ObjPtr pSymVar ]
    :TOK_DOT name=method_name pl=param_list
    {
        $pSymVar.NewObj( clsid( CStInvocationExpr ) );
        auto psvr = ( CStInvocationExpr* )$pSymVar;
        //psvr->m_strMethod = $name.ctx->getText();
        psvr->m_pParamList = $pl.pParamList;
    }
    ;

struct_variable returns [ ObjPtr pExpr ]
    : TOK_DOT ses=struct_elem_select
    { $pExpr = $ses.pExpr; }
    ;

struct_elem_select returns [ ObjPtr pExpr ]
    : var_access
    {
        // replace object CStSymbolicVariableRef with
        // CStMemberAccessExpr
        do{
            auto psvr = ( CStSymbolicVariableRef* )
                $var_access.pExpr;
            if( psvr == nullptr )
                break;

            ObjPtr pObj;
            pObj.NewObj(
                clsid( CStMemberAccessExpr ) );
            auto pmae =
                ( CStMemberAccessExpr* )pObj;

            if( psvr->IsReference() )
            {
                // ref_deref
                pmae->m_iRefRank = psvr->m_iRefRank;
            }

            pmae->m_strMember = psvr->m_strVarName;
            pmae->SetTokens(
                psvr->m_pStart, psvr->m_pStop );

            $pExpr = pObj;

        }while( 0 );
    }
    ;

subscript_list returns [ ObjPtr pExprList ]
    : TOK_LBRACKET expr_list TOK_RBRACKET
    {
        ObjPtr pObj;
        pObj.NewObj( clsid( CStSubscriptList ) );
        auto p = ( CStSubscriptList* )pObj;
        ObjVecPtr pvecObjs( $expr_list.pExprList );
        if( pvecObjs.IsEmpty() )
        {
            // TODO: emit error
        }
        else
        {
            p->m_vecIndices = ( *pvecObjs )();
            $pExprList = pObj;
            for( auto& elem : p->m_vecIndices )
            {
                CStAstNodeBase* pNode = elem;
                pNode->SetParent( p );
            }
        }
    }
    ;

expr_list returns [ ObjPtr pExprList ]
    : e1=expression ( TOK_COMMA e2+=expression )*
    {
        ObjVecPtr pvecObjs;
        pvecObjs.NewObj();
        (*pvecObjs)().push_back( $e1.pExpr );
        for( auto& elem : $e2 )
            (*pvecObjs)().push_back( elem->pExpr );
        $pExprList = pvecObjs;
    }
    ;

this_notation
    : TOK_THIS TOK_DOT
    ;

super_notation
    : TOK_SUPER TOK_DOT
    ;

// ============================================================
// Instance Path
// ============================================================

instance_path
    : namespace_hierarchy
    ;

global_name_space
    : TOK_DOT
    | TOK_UNDERSCORE TOK_DOT
    ;

// ============================================================
// Expression
// ============================================================

const_expr returns [ ObjPtr pExpr ]
    : expression
    {
        // TODO: evaluate the expression to obtain the
        // value and value type.
        $pExpr = $expression.pExpr;
    }
    ;

expression returns [ ObjPtr pExpr]
    : xe1=xor_expr
    {{
        ObjPtr pExpr;
        pExpr.NewObj( clsid( CStExpressionNode ) );
        auto p = ( CStExpressionNode* )pExpr;
        p->m_pSubExpr = $xe1.pExpr;
        $pExpr = pExpr;
    }}
    ( TOK_OR xe2=xor_expr
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStBinaryExpr ) );
        CStBinaryExpr* pb = pObj;
        pb->m_pLeft = $pExpr;
        pb->m_pRight = $xe2.pExpr;
        pb->m_eOperator = CStBinaryExpr::boOr;

        ObjPtr pExpr;
        pExpr.NewObj( clsid( CStExpressionNode ) );
        auto p = ( CStExpressionNode* )pExpr;
        p->m_pSubExpr = pObj;

        $pExpr = pExpr;
        CStAstNodeBase* pNode = $xe2.pExpr;
        pNode->SetParent( pb );
        pNode = $xe1.pExpr;
        pNode->SetParent( pb );
    }}
    )*
    ;

xor_expr returns [ ObjPtr pExpr ]
    : ae1=and_expr
    {{
        $pExpr = $ae1.pExpr;
    }}
    ( TOK_XOR ae2=and_expr
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStBinaryExpr ) );
        CStBinaryExpr* pb = pObj;
        pb->m_pLeft = $pExpr;
        pb->m_pRight = $ae2.pExpr;
        pb->m_eOperator = CStBinaryExpr::boXor;
        $pExpr = pObj;
        CStAstNodeBase* pNode = $ae2.pExpr;
        pNode->SetParent( pb );
        pNode = $ae1.pExpr;
        pNode->SetParent( pb );
    }}
    )*
    ;

and_expr returns [ ObjPtr pExpr ]
    : ce1=compare_expr
    {{
        $pExpr = $ce1.pExpr;
    }}
    ( ( TOK_AND | TOK_AND_OP ) ce2=compare_expr
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStBinaryExpr ) );
        CStBinaryExpr* pb = pObj;
        pb->m_pLeft = $pExpr;
        pb->m_pRight = $ce2.pExpr;
        pb->m_eOperator = CStBinaryExpr::boAnd;
        $pExpr = pObj;
        CStAstNodeBase* pNode = $ce2.pExpr;
        pNode->SetParent( pb );
        pNode = $ce1.pExpr;
        pNode->SetParent( pb );
    }}
    )*
    ;

compare_expr returns [ ObjPtr pExpr ]
    : ee1=equ_expr
    {{
        $pExpr = $ee1.pExpr;
    }}
    ( op=( TOK_EQUAL | TOK_NEQU ) ee2=equ_expr
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStBinaryExpr ) );
        CStBinaryExpr* pb = pObj;
        pb->m_pLeft = $pExpr;
        pb->m_pRight = $ee2.pExpr;
        pb->m_eOperator = ( $op.type == TOK_EQUAL ) ?
            CStBinaryExpr::boEqual :
            CStBinaryExpr::boNotEqual;
        $pExpr = pObj;
        CStAstNodeBase* pNode = $ee2.pExpr;
        pNode->SetParent( pb );
        pNode = $ee1.pExpr;
        pNode->SetParent( pb );
    }}
    )*
    ;

equ_expr returns [ ObjPtr pExpr ]
    : ade1=add_expr
    {{
        $pExpr = $ade1.pExpr;
    }}
    ( op=( TOK_LT | TOK_LE | TOK_GT | TOK_NLE ) ade2=add_expr
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStBinaryExpr ) );
        CStBinaryExpr* pb = pObj;
        pb->m_pLeft = $pExpr;
        pb->m_pRight = $ade2.pExpr;
        switch( $op.type )
        {
        case TOK_LE:
            pb->m_eOperator = CStBinaryExpr::boLessEqual;
            break;
        case TOK_GT:
            pb->m_eOperator = CStBinaryExpr::boGreaterThan;
            break;
        case TOK_NLE:
            pb->m_eOperator = CStBinaryExpr::boGreaterEqual;
            break;
        default:
            pb->m_eOperator = CStBinaryExpr::boLessThan;
            break;
        }
        $pExpr = pObj;
        CStAstNodeBase* pNode = $ade2.pExpr;
        pNode->SetParent( pb );
        pNode = $ade2.pExpr;
        pNode->SetParent( pb );
    }}
    )*
    ;

add_expr returns [ ObjPtr pExpr ]
    : t1=term
    {{
        $pExpr = $t1.pExpr;
    }}
    ( op=( TOK_ADD | TOK_MINUS ) t2=term
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStBinaryExpr ) );
        CStBinaryExpr* pb = pObj;
        pb->m_pLeft = $pExpr;
        pb->m_pRight = $t2.pExpr;
        pb->m_eOperator = ( $op.type == TOK_ADD ) ?
            CStBinaryExpr::boAdd : CStBinaryExpr::boSub;
        $pExpr = pObj;
        CStAstNodeBase* pNode = $t2.pExpr;
        pNode->SetParent( pb );
        pNode = $t2.pExpr;
        pNode->SetParent( pb );
    }}
    )*
    ;

term returns [ ObjPtr pExpr ]
    : pe1=power_expr
    {{
        $pExpr = $pe1.pExpr;
    }}
    ( op=( TOK_MUL | TOK_DIV | TOK_MOD ) pe2=power_expr
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStBinaryExpr ) );
        CStBinaryExpr* pb = pObj;
        pb->m_pLeft = $pExpr;
        pb->m_pRight = $pe2.pExpr;
        if( $op.type == TOK_DIV )
            pb->m_eOperator = CStBinaryExpr::boDiv;
        else if( $op.type == TOK_MOD )
            pb->m_eOperator = CStBinaryExpr::boMod;
        else
            pb->m_eOperator = CStBinaryExpr::boMul;
        $pExpr = pObj;
        CStAstNodeBase* pNode = $pe2.pExpr;
        pNode->SetParent( pb );
        pNode = $pe1.pExpr;
        pNode->SetParent( pb );
    }}
    )*
    ;

power_expr returns [ ObjPtr pExpr ]
    : ue1=unary_expr
    {{
        $pExpr = $ue1.pExpr;
    }}
    ( TOK_POWER ue2=unary_expr
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStBinaryExpr ) );
        CStBinaryExpr* pb = pObj;
        pb->m_pLeft = $pExpr;
        pb->m_pRight = $ue2.pExpr;
        pb->m_eOperator = CStBinaryExpr::boPower;
        $pExpr = pObj;
        CStAstNodeBase* pNode = $ue2.pExpr;
        pNode->SetParent( pb );
        pNode = $ue1.pExpr;
        pNode->SetParent( pb );
    }}
    )*
    ;

unary_expr returns [ ObjPtr pExpr ]
    : ( op=TOK_NOT | op=TOK_ADD | op=TOK_MINUS | op=TOK_CARET )? pe=primary_expr
    {{
        $pExpr = $pe.pExpr;
        // unary '+' does not change the operand
        if( $op.type != 0 && $op.type != TOK_ADD &&
            !$pExpr.IsEmpty() )
        {
            ObjPtr pObj;
            pObj.NewObj( clsid( CStUnaryExpr ) );
            CStUnaryExpr* pu = pObj;
            pu->m_pOperand = $pe.pExpr;
            if( $op.type == TOK_MINUS )
                pu->m_eOperator = CStUnaryExpr::uoNeg;
            else if( $op.type == TOK_NOT )
                pu->m_eOperator = CStUnaryExpr::uoNot;
            else
                pu->m_eOperator = CStUnaryExpr::uoCaret;
            $pExpr = pObj;
            CStAstNodeBase* pNode = $pe.pExpr;
            pNode->SetParent( pu );
        }
    }}
    ;

// Only the parenthesized form produces an expression
// node for now: constant, variable_access, enum_value,
// namedval_value, func_call and invocation do not
// return one yet.
primary_expr returns [ ObjPtr pExpr ]
    : constant
    {  $pExpr = $constant.pNode; }
    | ev=enum_value
    {{
        auto pParser = static_cast< CStParser* >( this );
        $pExpr = stc::primary_expr::BuildStValueRefNode(
            pParser->GetParseContext(), $ev.pNode );
        if( $pExpr->GetClsid() == 
            clsid( CStAmbiguousValueRef ) )
        {
            auto pParser =
                static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            // resolving the ambiguous value ref does
            // not require a symbol associated.  so no
            // third param pSym to AddUnsolved, we
            // simply want to convert the
            // CStAmbiguousValueRef to
            // CStNamedvalValueRef/CStEnumValueRef.
            CParamList oParams;
            oParams.Push( $pExpr );
            ScopePtr pCurScope = ost.GetCurrentScope();
            oParams.Push( pCurScope );

            ost.AddUnsolved( $pExpr,
            ([]( ObjPtr& pObj, void* pctx )->gint32
            {
                gint32 ret = 0;
                do{
                    auto pCtx = reinterpret_cast
                        < CStParseContext* >( pctx );
                    auto ost = pCtx->m_oSymTab;
                    CParamList oParams(
                        ( IConfigDb* )pObj );
                    CStAmbiguousValueRef* pExpr = nullptr;
                    oParams.GetPointer( 0, pExpr );
                    CStScope* pScope;
                    oParams.GetPointer( 1, pScope );
                    if( !pExpr || !pScope )
                    {
                        ret = -EINVAL;
                        break;
                    }
                    ost.PushScope( ScopePtr( pScope ) );
                    auto pObj = primary_expr::BuildStValueRefNode( 
                        pCtx, ObjPtr( pExpr ) );
                    ost.PopScope();
                    if( pObj.IsEmpty() )
                    {
                        ret = -EFAULT;
                        break;
                    }
                    if( pObj->GetClsid() ==
                        clsid( CStAmbiguousValueRef ) )
                    {
                        ret = -ENOENT;
                        break;
                    }
                    // TODO replace the
                    // AmbiguousValueRef node with pObj

                }while( 0 );
                return ret;
            }));
        }
    }}
    | namedval_value
     {  /* unreachable alternative */ }
    | va=variable_access
    { $pExpr = $va.pExpr; }

    // IEC extension: invocation as primary_expr
    // | invocation
    // | func_call
    // { /* unreachable alternative */ }
    | rv=ref_value
    { $pExpr = $rv.pExpr; }
    | TOK_LPAREN ec=expression TOK_RPAREN
    {{ $pExpr = $ec.pExpr; }}
    ;

variable_access returns [ ObjPtr pExpr ]
    : sv=symbolic_variable mpa=multibit_part_access?
    {
        auto psvr = ( CStSymbolicVariableRef*)$sv.pExpr;
        if( $mpa.ctx )
        {
            psvr->m_oMbaValue = $mpa.oValPair;
            psvr->SetTokens( $sv.start, $mpa.stop );
        }
        else
        {
            psvr->SetTokens( $sv.start, $sv.stop );
        }
        $pExpr = $sv.pExpr;
    }
    ;

param_list returns [ ObjPtr pParamList ]
    : TOK_LPAREN pal=param_assign_list? TOK_RPAREN
    {{
        if( $pal.ctx )
            $pParamList = $pal.pParamList;
    }}
    ;
func_call
    : func_access param_list
    ;

derived_func_name
    : identifier
    ;

// ============================================================
// Constants
// ============================================================

constant returns [ ObjPtr pNode ]
    : nl = numeric_literal
    {{
        ObjPtr pNode;
        pNode.NewObj( clsid( CStConstValueNode ) );
        auto pConst = ( CStConstValueNode* )pNode;
        pConst->m_oValue = { $nl.pair.first,
             Variant( $nl.pair.second ) };
        $pNode = pNode;
    }}
    | sl = string_literal
    {{
        ObjPtr pNode;
        pNode.NewObj( clsid( CStConstValueNode ) );
        auto pConst = ( CStConstValueNode* )pNode;
        pConst->m_oValue = { $sl.pair.first,
             Variant( $sl.pair.second ) };
        $pNode = pNode;
    }}
    | tl = time_literal
    {{
        ObjPtr pNode;
        pNode.NewObj( clsid( CStConstValueNode ) );
        auto pConst = ( CStConstValueNode* )pNode;
        pConst->m_oValue = { $tl.pair.first,
             Variant( $tl.pair.second ) };
        $pNode = pNode;
    }}
    | bl = bool_literal
    {{
        ObjPtr pNode;
        pNode.NewObj( clsid( CStConstValueNode ) );
        auto pConst = ( CStConstValueNode* )pNode;
        pConst->m_oValue = { $bl.pair.first,
             Variant( $bl.pair.second ) };
        $pNode = pNode;
    }}
    | bsl = bit_str_literal
    {{
        ObjPtr pNode;
        pNode.NewObj( clsid( CStConstValueNode ) );
        auto pConst = ( CStConstValueNode* )pNode;
        pConst->m_oValue = { $bsl.pair.first,
             Variant( $bsl.pair.second ) };
        $pNode = pNode;
    }}
    ;

numeric_literal returns [ std::pair< int, ObjPtr > pair ]
    : td=TOK_INT
    {{
        $pair = ParseStNumericLiteral(
            $td.text.c_str(), stparser::TOK_INT );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $td,
                "Invalid numeric literal:'%s'.",
                $td.text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleNumeric_literal );
        }
    }}
    | td=TOK_REAL
    {{
        $pair = ParseStNumericLiteral(
            $td.text.c_str(), stparser::TOK_REAL );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $td,
                "Invalid numeric literal:'%s'.",
                $td.text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleNumeric_literal );
        }
    }}
    ;

time_literal returns [ std::pair< int, ObjPtr > pair ]
    : td=TOK_DURATION
    {{
        $pair = ParseStDuration( $td.text.c_str() );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $td,
                "Invalid time literal:'%s'.",
                $td.text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleTime_literal );
        }
    }}
    | td=TOK_TIME_OF_DAY
    {{
        $pair = ParseStTimeLiteral(
            $td.text.c_str(), stparser::TOK_TIME_OF_DAY );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $td,
                "Invalid time literal:'%s'.",
                $td.text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleTime_literal );
        }
    }}
    | td=TOK_DATE
    {{
        $pair = ParseStTimeLiteral(
            $td.text.c_str(), stparser::TOK_DATE );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $td,
                "Invalid time literal:'%s'.",
                $td.text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleTime_literal );
        }
    }}
    | td=TOK_DATE_TIME
    {{
        $pair = ParseStTimeLiteral(
            $td.text.c_str(), stparser::TOK_DATE_TIME );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $td,
                "Invalid time literal:'%s'.",
                $td.text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleTime_literal );
        }
    }}
    ;

string_literal returns [ std::pair< int, ObjPtr > pair ]
    : td=TOK_CHAR_LITERAL
    {{
        $pair = ParseStStringLiteral(
            $td.text.c_str(), stparser::TOK_CHAR_LITERAL );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $td,
                "Invalid string literal:'%s'.",
                $td.text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleString_literal );
        }
    }}
    | td=TOK_WCHAR_LITERAL
    {{
        $pair = ParseStStringLiteral(
            $td.text.c_str(), stparser::TOK_WCHAR_LITERAL );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $td,
                "Invalid string literal:'%s'.",
                $td.text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleString_literal );
        }
    }}
    | td=TOK_UCHAR_LITERAL
    {{
        $pair = ParseStStringLiteral(
            $td.text.c_str(), stparser::TOK_UCHAR_LITERAL );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $td,
                "Invalid string literal:'%s'.",
                $td.text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleString_literal );
        }
    }}
    ;

bool_value
    : TOK_INT // value must be 0 or 1
    | TOK_TRUE
    | TOK_FALSE
    ;

bool_literal returns [ std::pair< int, ObjPtr > pair ]
    : bv=bool_value
    {{
        $pair = ParseStBoolLiteral( $text.c_str() );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $bv.start,
                "Invalid bool literal:'%s'.",
                $text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleBool_literal );
        }
    }}
    | bool_type_name TOK_PUNC bv=bool_value
    {{
        $pair = ParseStBoolLiteral( $text.c_str() );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $bv.start,
                "Invalid bool literal:'%s'.",
                $text.c_str() );
        }
        else
        {
            CCfgOpener oCfg(
                ( IConfigDb* )$pair.second );
            oCfg.SetIntProp(
                propStRuleId, RuleBool_literal );
        }
    }}
    ;

bit_str_literal returns [ std::pair< int, ObjPtr > pair ]
    : v=TOK_INT
    {{
        $pair = ParseStBitStrLiteral( $text.c_str() );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $v,
                "Invalid bit string literal:'%s'.",
                $text.c_str() );
        }
    }}
    | bit_str_type_name TOK_PUNC v=TOK_INT
    {{
        $pair = ParseStBitStrLiteral( $text.c_str() );
        if( $pair.second.IsEmpty() )
        {
            auto pParser = static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            pCtx->LogError( $v,
                "Invalid bit string literal:'%s'.",
                $text.c_str() );
        }
    }}
    ;

bool_type_name
    : TOK_BOOL
    ;

// ============================================================
// Statements
// ============================================================

statement returns [ ObjPtr pStmt ]
    : as=assignment_statement
    {{ $pStmt = $as.pAssign; }}
    | assignment_attempt
    | selection_statement
    | iteration_statement
    | subprog_ctrl_stmt
    ;

stmt_list returns [ ObjPtr pStmtList ]
    : ( d+=statement semicolons )*
    {
        ObjVecPtr pStmtList( true );
        std::vector< ObjPtr >& vecStmts =
            ( *pStmtList )();
        for( auto& elem : $d )
            vecStmts.push_back( elem->pStmt );
        $pStmtList = pStmtList;
    }
    ;

assignment_statement returns [ ObjPtr pAssign ]
    // extended the iec 61131-3 spec. the origin
    // syntax is 'expression TOK_ASSIGN expression'
    : lhs=expression TOK_ASSIGN rhs=expression
    {
        ObjPtr pObj;
        pObj.NewObj( clsid( CStAssignStmt ) );
        auto pas = ( CStAssignStmt* )pObj;
        pas->m_pLValue = $lhs.pExpr;
        if( $rhs.ctx )
            pas->m_pRValue = $rhs.pExpr;
        $pAssign = pObj;
    }
    ;

assignment_attempt
    : expression TOK_QASSIGN expression 
    ;

subprog_ctrl_stmt
    : expression
    | TOK_SUPER TOK_LPAREN TOK_RPAREN
    | TOK_RETURN
    // |invocation
    // {{ /* unreachable alternative */ }}
    // | func_call
    // {{ /* unreachable alternative */ }}
    ;

method_name:
    identifier
    ;

fb_inst_name_or_class_inst_name:
    fb_instance_name
    | class_instance_name
    ;

invocation_header returns [ ObjPtr pSymVar ]
    : ( TOK_THIS TOK_DOT )?  ((fb=fb_inst_name_or_class_inst_name TOK_DOT)+) name=method_name
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStSymbolicVariableRef ) );
        auto psv = ( CStSymbolicVariableRef* )pObj;
        psv->m_strVarName = $name.ctx->getText();
        if( $fb.ctx )
            psv->m_strQualified = $fb.ctx->getText();
        if( $TOK_THIS )
            psv->m_bThis = true;
        psv->m_bCall = true;
        RegStObj( pObj );
        $pSymVar = pObj;
    }}
    | TOK_THIS
    {{
        ObjPtr pObj;
        pObj.NewObj( clsid( CStSymbolicVariableRef ) );
        auto psv = ( CStSymbolicVariableRef* )pObj;
        psv->m_bThis = true;
        psv->m_bCall = true;
        RegStObj( pObj );
        $pSymVar = pObj;
    }}
    | fb_instance_name
    {{ /* unreachable alternative */ }}
    | method_name
    {{ /* unreachable alternative */ }}
    ;

invocation returns [ ObjPtr pSymVar ]
    : ih=invocation_header pl=param_list
    {{
        $pSymVar = $ih.pSymVar;
        auto psv = ( CStSymbolicVariableRef* )$pSymVar;
        psv->m_pParamList = $pl.pParamList;
    }}
    ;
    

selection_statement
    : if_statement
    | case_statement
    ;

if_statement
    : TOK_IF expression TOK_THEN stmt_list
      elseif_statement*
      else_branch?
      TOK_END_IF
    ;

elseif_statement
    : TOK_ELSIF expression TOK_THEN stmt_list
    ;

else_branch
    : TOK_ELSE stmt_list
    ;

case_statement
    : TOK_CASE expression TOK_OF
      case_selection+
      else_statement?
      TOK_END_CASE
    ;

case_selection
    : case_list TOK_COLON stmt_list
    ;

case_list
    : case_list_elem (TOK_COMMA case_list_elem)*
    ;

case_list_elem
    : subrange
    | const_expr
    ;

iteration_statement
    : for_statement
    | while_statement
    | repeat_statement
    | TOK_EXIT
    | TOK_CONTINUE
    ;

for_statement
    : TOK_FOR control_variable TOK_ASSIGN for_list TOK_DO stmt_list TOK_END_FOR
    ;

control_variable
    : identifier
    ;

for_list
    : expression TOK_TO expression (TOK_BY expression)?
    ;

while_statement
    : TOK_WHILE expression TOK_DO stmt_list
      TOK_END_WHILE
    ;

repeat_statement
    : TOK_REPEAT stmt_list
      TOK_UNTIL expression
      TOK_END_REPEAT
    ;

ref_assign returns [ ObjPtr pItem ]
    : name=ref_name TOK_ASSIGN ( ref_name | ref_value | rd=ref_deref )
    {{
        CParamList oItem;
        oItem.Push( $name.ctx->getText() );
        if( $rd.ctx )
            oItem.Push( $rd.pExpr );
        else
            oItem.Push( ObjPtr() );
        $pItem = oItem.GetCfg();
    }}
    ;

// ============================================================
// Function Block Declaration
// ============================================================

fb_decl returns [ ObjPtr pDecl ]
    : TOK_FUNCTION_BLOCK intro=opt_internal
      fbm=fb_modifier? name=derived_fb_name
      udl=using_directive_list?
      ec=extends_clause?
      ic=implements_clause?
      {{
          auto pParser =
              static_cast< CStParser* >( this );
          auto pCtx = pParser->GetParseContext();
          auto& ost = pCtx->m_oSymTab;

          ObjPtr pObj;
          pObj.NewObj( clsid( CStFunctionBlockDecl ) );
          auto pfb = ( CStFunctionBlockDecl* )pObj;
          std::string strName = $name.ctx->getText();
          pfb->m_iTypeId = stparser::TOK_FUNCTION_BLOCK;
          pfb->m_iDirectType =
              stparser::TOK_FUNCTION_BLOCK;
          pfb->m_bInternal =
              ( $intro.ctx->TOK_INTERNAL() != nullptr );
          if( $fbm.ctx != nullptr )
              pfb->m_eModifier =
                  ( CStFunctionBlockDecl::enumModifier )
                  $fbm.iMod;
          if( $ec.ctx != nullptr )
              pfb->m_strExtends = $ec.strBase;
          if( $ic.ctx != nullptr &&
              !$ic.pNames.IsEmpty() )
          {
              StrVecPtr pNames( $ic.pNames );
              if( !pNames.IsEmpty() )
              {
                  for( auto& elem : ( *pNames )() )
                      pfb->m_mapImplements.insert(
                          { elem, nullptr } );
              }
          }
          RegStObj( pObj );

          USINGS_ARR vecUsings;
          if( $udl.ctx != nullptr )
              vecUsings = $udl.vecUsings;
          pfb->m_vecUsings = vecUsings;

          // declare the FB before its members are parsed, so
          // THIS/SUPER and forward references can bind while
          // the POU scope is current
          auto pSym = ost.DeclareScopeOwner(
              symFunctionBlock, scopePou,
              strName, pObj, vecUsings );
          if( pSym.IsEmpty() )
          {
              pCtx->LogError( $name.start,
                  "Error: '%s' already defined",
                  strName.c_str() );
              // keep the members out of the enclosing scope
              ost.PushScope( scopePou, strName );
          }
          else
          {
              pfb->m_pSymbol = pSym;
          }
          pSym->m_hDeclNode = pfb->GetHandle();
          $pDecl = pObj;
      }}
      fb_var_decls*
      mpl=method_or_property_list?
      body=opt_fb_body
      TOK_END_FUNCTION_BLOCK
      {{
          auto pParser =
              static_cast< CStParser* >( this );
          auto pCtx = pParser->GetParseContext();
          auto& ost = pCtx->m_oSymTab;
          auto pfb = ( CStFunctionBlockDecl* )$pDecl;
          if( pfb != nullptr )
          {
              auto pSym = pfb->m_pSymbol;
              if( pSym != nullptr )
                  pSym->SetTokens(
                      $TOK_FUNCTION_BLOCK,
                      $TOK_END_FUNCTION_BLOCK );

              if( $mpl.ctx )
              {
                  auto& vecMeth = pfb->m_vecMethods;
                  auto& vecProp = pfb->m_vecProperties;
                  for( auto& elem : $mpl.vecMethods )
                  {
                      if( elem->GetClsid() ==
                          clsid( CStMethodDecl ) )
                          vecMeth.push_back( elem );
                      else if( elem->GetClsid() ==
                          clsid( CStPropertyDecl ) )
                          vecProp.push_back( elem );
                  }
              }
              pfb->m_pStmtList = $body.pStmtList;
              gint32 ret = pfb->ResolveSymbol(
                  pCtx, symFunctionBlock );
              if( ret == -ENOENT )
              {
                  ret = ost.AddUnsolved( $pDecl,
                  ([]( ObjPtr& pObj, void* pctx )->gint32
                  {
                      gint32 ret = 0;
                      auto pCtx = reinterpret_cast
                          < CStParseContext* >( pctx );
                      auto& ost = pCtx->m_oSymTab;
                       auto pfb = ( CStFunctionBlockDecl* )pObj;
                       auto pSym = pfb->m_pSymbol;
                       if( pSym )
                       {
                           auto pScope = pSym->m_pDefScope;
                           if( pScope )
                            {
                                ost.PushScope(
                                    ObjPtr( pScope ) );
                                ret = pfb->ResolveSymbol(
                                    pctx, symFunctionBlock );
                                ost.PopScope();
                            }
                        }
                        else
                        {
                            ret = -EFAULT;
                        }
                        return ret;
                    }), pSym );
                }
                ost.PopScope();
            }
        }}
    ;

opt_fb_body returns [ ObjPtr pStmtList ]
    : /* empty */ 
    |d=fb_body
    { $pStmtList = $d.pStmtList; }
    ;

fb_body returns [ ObjPtr pStmtList ]
    : d=stmt_list
    { $pStmtList = $d.pStmtList; }
//  | SFC
//  | ladder_diagram
//  | fb_diagram
//  | other_languages
    ;

fb_decl_init
    : fb_decl_no_init (TOK_ASSIGN struct_init)?
    ;

fb_decl_no_init
    : fb_name (TOK_COMMA fb_name )* TOK_COLON fb_type_access
    ;

fb_modifier returns [ gint32 iMod ]
    : TOK_ABSTRACT
    { $iMod = CStFunctionBlockDecl::fbmAbstract; }
    | TOK_FINAL
    { $iMod = CStFunctionBlockDecl::fbmFinal; }
    ;

derived_fb_name
    : identifier
    ;

fb_name
    : derived_fb_name
    | { IsStdFbName() }? std_fb_name
    ;

std_fb_name: identifier;

using_directive_list returns [ std::vector<ObjPtr> vecUsings ]
    : ( ud = using_directive
        {
            if( !$ud.pNode.IsEmpty() )
                $vecUsings.push_back( $ud.pNode );
        }
    )+
    ;

using_directive returns [rpcf::ObjPtr pNode]
    : TOK_USING first = namespace_hierarchy (TOK_COMMA rest+=namespace_hierarchy)* semicolons
      {
          int lineno = $first.start->getLine();
          DebugPrint( 0, "Current line %d", lineno);

          std::string strPath = $first.ctx->getText();
          auto& pctx = $first.ctx;
          pctx->stop->getText();

          rpcf::ObjPtr pObj;
          pObj.NewObj( clsid( CStUsingDirective ) );
          CStUsingDirective* pud = pObj;
          if( !pud->AddNamespace( strPath, ObjPtr() ) )
          {
            auto pParser =
                static_cast<CStParser*>(this);
              CStParseContext* pCtx =
                pParser->GetParseContext();
              pCtx->LogError( $first.start,
                  "Duplicate path in USING directive:'%s'",
                  strPath.c_str() );
              $pNode = ObjPtr();
          }
          else
              $pNode = pObj;

          // Skip processing if initial path failed
          if (!$rest.empty()) 
          {
              CStUsingDirective* pud = $pNode;
              auto pCurCtx = $rest.back();
              std::string strPath = pCurCtx->getText();
              if( !pud->AddNamespace(
                  strPath, ObjPtr()))
              {
                  auto pParser = 
                      static_cast<CStParser*>(this);
                  CStParseContext* pCtx =
                    pParser->GetParseContext();
                  pCtx->LogError( pCurCtx->start, 
                      "Duplicate path in USING "
                      "directive '%s'.",
                      strPath.c_str());
              }
          }
      }
      ;

extends_clause returns [ std::string strBase ]
    : TOK_EXTENDS ip=instance_path
    { $strBase = $ip.ctx->getText(); }
    ;

implements_clause returns [ ObjPtr pNames ]
    : TOK_IMPLEMENTS inl=interface_name_list
    { $pNames = $inl.pNames; }
    ;

interface_name_list returns [ ObjPtr pNames ]
    : first=instance_path
      ( TOK_COMMA rest+=instance_path )*
    {{
        StrVecPtr pvec( true );
        auto& vec = ( *pvec )();
        vec.push_back( $first.ctx->getText() );
        for( auto& elem : $rest )
            vec.push_back( elem->getText() );
        $pNames = pvec;
    }}
    ;

fb_var_decls
    : fb_io_var_decls
    | func_var_decls
    | temp_var_decls
    | other_var_decls
    ;

fb_io_var_decls
    : fb_input_decls
    | fb_output_decls
    | in_out_decls
    ;

fb_input_decls
    : TOK_VAR_INPUT rt=retain?
      ( d+=fb_input_decl semicolons )*
      TOK_END_VAR
    {{
        ObjPtr pList;
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                pList, p->pElemInfo );
        }
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        bool bRetain = $rt.ctx != nullptr &&
            ( $rt.tokid == stparser::TOK_RETAIN );
        bool bNonRetain = $rt.ctx != nullptr &&
            ( $rt.tokid == stparser::TOK_NON_RETAIN );
        stc::var_decl::BuildStVarDeclsForCurrentPou(
            pCtx, pList, CStVarDeclNode::vcInput,
            false, bRetain, bNonRetain );
    }}
    ;

fb_input_decl_list
    : fb_input_decl semicolons 
    ;

fb_input_decl returns [ ObjPtr pElemInfo ]
    : vdi=var_decl_init
    {{ $pElemInfo = $vdi.pElemInfo; }}
    | lvd=loc_var_decl
    {{ $pElemInfo = $lvd.pElemInfo; }}
//  | edge_decl
    ;

fb_output_decls
    : TOK_VAR_OUTPUT rt=retain?
      ( d+=fb_output_decl semicolons )*
      TOK_END_VAR
    {{
        ObjPtr pList;
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                pList, p->pElemInfo );
        }
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        bool bRetain = $rt.ctx != nullptr &&
            ( $rt.tokid == stparser::TOK_RETAIN );
        bool bNonRetain = $rt.ctx != nullptr &&
            ( $rt.tokid == stparser::TOK_NON_RETAIN );
        stc::var_decl::BuildStVarDeclsForCurrentPou(
            pCtx, pList, CStVarDeclNode::vcOutput,
            false, bRetain, bNonRetain );
    }}
    ;

fb_output_decl_list
    : fb_output_decl semicolons
    ;

fb_output_decl returns [ ObjPtr pElemInfo ]
    : vdi=var_decl_init
    {{ $pElemInfo = $vdi.pElemInfo; }}
    | lvd=loc_var_decl
    {{ $pElemInfo = $lvd.pElemInfo; }}
    ;

func_var_decls
    : external_var_decls
    | var_decls
    ;

external_decls returns [ ObjPtr pList ]
    : e=external_decl (semicolons d+=external_decl)* opt_semicolons
    {{
        stc::var_decl::AppendStDecl(
            $pList, $e.pElemInfo );
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                $pList, p->pElemInfo );
        }
    }}
    ;

external_decl returns [ ObjPtr pElemInfo ]
    : ( nh=namespace_hierarchy TOK_DOT )?
        gvn=global_var_name TOK_COLON
        emi=external_spec
    {{
        CParamList oElemInfo;
        stdstr strName;
        if( $nh.ctx )
            strName = $nh.ctx->getText() + ".";
        strName += $gvn.ctx->getText();
        StrVecPtr pvecNames( true );
        ( *pvecNames )().push_back( strName );
        oElemInfo.Push( pvecNames );
        oElemInfo.SetIntProp(
            propStRuleId, RuleExternal_decl );
        if( !$emi.pTypeInfo.IsEmpty() )
            oElemInfo.SetObjPtr(
                propStTypeData, $emi.pTypeInfo );
        oElemInfo.SetIntPtr(
            4, ( guint32* )( $nh.ctx != nullptr ?
                $nh.start : $gvn.start ) );
        oElemInfo.SetIntPtr(
            5, ( guint32* )$emi.stop );
        $pElemInfo = oElemInfo.GetCfg();
    }};

var_decls
    : TOK_VAR oc=opt_constant as=access_spec? ovd=opt_var_decls_init TOK_END_VAR
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        bool bConstant =
            ( $oc.tokid == stparser::TOK_CONSTANT );
        enumVarAccessType iat = vaPublic;
        if( $as.ctx )
            iat = ( enumVarAccessType )
                $as.iAcc;
        stc::var_decl::BuildStVarDeclsForCurrentPou(
            pCtx, $ovd.pList, CStVarDeclNode::vcLocal,
            bConstant, false, false, iat );

    }}
    ;

var_decl returns [ ObjPtr pElemInfo ]
    : il=identifier_list TOK_COLON vt=var_type
    {{
        CParamList oElemInfo;
        oElemInfo.Push( $il.pNames );
        oElemInfo.SetIntProp(
            propStRuleId, RuleVar_decl );
        if( !$vt.pTypeInfo.IsEmpty() )
            oElemInfo.SetObjPtr(
                propStTypeData, $vt.pTypeInfo );
        oElemInfo.SetIntPtr(
            4, ( guint32* )$il.start );
        oElemInfo.SetIntPtr(
            5, ( guint32* )$vt.stop );
        $pElemInfo = oElemInfo.GetCfg();
    }}
    ;

var_decl_init returns [ ObjPtr pElemInfo ]
    : vl=variable_list TOK_COLON vdiss=var_decl_init_simple_set
    {{
         CParamList oElemInfo;
         oElemInfo.Push( $vl.pvecNames );
         oElemInfo.SetIntProp(
            propStRuleId, RuleVar_decl_init );
         oElemInfo.SetObjPtr(
            propStTypeData, $vdiss.pTypeInfo );
         oElemInfo.SetIntPtr(
            4, ( guint32* )$vl.start );
         oElemInfo.SetIntPtr(
            5, ( guint32* )$vdiss.stop );
        $pElemInfo = oElemInfo.GetCfg();
    }}
    | avdi=array_var_decl_init
    {{
        $pElemInfo = $avdi.pVarInfo;
    }}
    | svdi=struct_var_decl_init
    {{
        $pElemInfo = $svdi.pVarInfo;
    }}
    | fb_decl_init
    {{ /* unreachable alternative */ }}
    | interface_spec_init
    {{ /* unreachable alternative */ }}
    ;

ambiguous_var_decl_init
    : array_type_access (TOK_ASSIGN array_init)?
    | struct_type_access ( TOK_ASSIGN struct_init )?
    | fb_type_access ( TOK_ASSIGN struct_init )?
    | interface_type_access ( TOK_ASSIGN interface_value )?
    | ambiguous_spec_decl
    ;

identifier_list returns [ ObjPtr pNames ]
    : first=identifier (TOK_COMMA rest+=identifier)*
    {{
        StrVecPtr pvec( true );
        auto& vec = ( *pvec )();
        vec.push_back( $first.ctx->getText() );
        for( auto& elem : $rest )
            vec.push_back( elem->getText() );
        $pNames = pvec;
    }}
    ;

identifier
    : TOK_ID
    | keywords_var_name
    ;

temp_var_decls
    : TOK_VAR_TEMP
      ( d+=temp_var_decl semicolons )*
      TOK_END_VAR
    {{
        ObjPtr pList;
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                pList, p->pElemInfo );
        }
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        stc::var_decl::BuildStVarDeclsForCurrentPou(
            pCtx, pList, CStVarDeclNode::vcTemp,
            false, false, false );
    }}
    ;

temp_var_decl returns [ ObjPtr pElemInfo ]
    : vd=var_decl
    {{ $pElemInfo = $vd.pElemInfo; }}
    | ref_var_decl
    | interface_var_decl
    ;

loc_var_decl returns [ ObjPtr pElemInfo ]
    : vn=variable_name la=locate_at TOK_COLON lvi=loc_var_init
    {{
        StrVecPtr pvecNames( true );
        ( *pvecNames )().push_back( $vn.ctx->getText() );
        CParamList oElemInfo;
        oElemInfo.Push( pvecNames );
        oElemInfo.SetIntProp(
            propStRuleId, RuleLoc_var_decl );
        oElemInfo.SetObjPtr(
            propStTypeData, $lvi.pTypeInfo );
        if( !$la.pAddr.IsEmpty() )
            oElemInfo.SetObjPtr(
                propStDirectAddr, $la.pAddr );
        oElemInfo.SetIntPtr(
            4, ( guint32* )$vn.start );
        oElemInfo.SetIntPtr(
            5, ( guint32* )$lvi.stop );
        $pElemInfo = oElemInfo.GetCfg();
    }}
    ;

loc_var_init returns [ ObjPtr pTypeInfo ]
    : s1=simple_spec_init
    {{ $pTypeInfo = $s1.pTypeInfo; }}
    | s2=array_spec_init
    {{ $pTypeInfo = $s2.pTypeInfo; }}
    | s3=struct_spec_init
    {{ $pTypeInfo = $s3.pTypeInfo; }}
    | s4=string_spec_init
    {{ $pTypeInfo = $s4.pTypeInfo; }}
    ;

ref_var_decl
    : variable_list TOK_COLON ref_spec
    ;

interface_type_access
    : instance_path
    ;

interface_var_decl
    : variable_list TOK_COLON interface_type_access
    ;

other_var_decls
    : retain_var_decls
    | no_retain_var_decls
    ;

retain_var_decls
    : TOK_VAR TOK_RETAIN (as=access_spec)?
    ( d+=var_decls_init_set semicolons )*
    TOK_END_VAR
    {{
        ObjPtr pList;
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                pList, p->pElemInfo );
        }
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        enumVarAccessType iat = vaPublic;
        if( $as.ctx )
            iat = ( enumVarAccessType )
                $as.iAcc;
        stc::var_decl::BuildStVarDeclsForCurrentPou(
            pCtx, pList, CStVarDeclNode::vcLocal,
            false, true, false, iat );
    }}
    ;

no_retain_var_decls
    : TOK_VAR TOK_NON_RETAIN (as=access_spec)?
    ( d+=var_decls_init_set semicolons )*
    TOK_END_VAR
    {{
        ObjPtr pList;
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                pList, p->pElemInfo );
        }
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        enumVarAccessType iat = vaPublic;
        if( $as.ctx )
            iat = ( enumVarAccessType )
                $as.iAcc;
        stc::var_decl::BuildStVarDeclsForCurrentPou(
            pCtx, pList, CStVarDeclNode::vcLocal,
            false, false, true, iat );
    }}
    ;

retain returns [ gint32 tokid ]
    : TOK_RETAIN
    { $tokid = stparser::TOK_RETAIN; }
    | TOK_NON_RETAIN
    { $tokid = stparser::TOK_NON_RETAIN; }
    ;

access_spec returns [ gint32 iAcc ]
    : TOK_PRIVATE
    { $iAcc = vaPrivate; }
    | TOK_PUBLIC
    { $iAcc = vaPublic; }
    | TOK_PROTECTED
    { $iAcc = vaProtected; }
    | TOK_INTERNAL
    { $iAcc = vaInternal; }
    ;

method_or_property_list returns [ std::vector< ObjPtr > vecMethods ]
    : d+=method_or_property+
    {{
        for( auto& elem : $d )  
            $vecMethods.push_back( elem->pDecl );
    }}
    ;

method_or_property returns [ ObjPtr pDecl ]
    : md=method_decl
    { $pDecl = $md.pDecl; }
    | pd=property_decl
    { $pDecl = $pd.pDecl; }
    ;

opt_data_type_access returns [ ObjPtr pDataInfo ]
    : /* empty */
    | TOK_COLON d=data_type_access
    { $pDataInfo = $d.pDataInfo; } 
    ;

opt_io_var_decls
    : /* empty */
    | io_var_decls
    ;

io_var_decls
    : input_decls
    | output_decls
    | in_out_decls
    ;

input_decls
    : TOK_VAR_INPUT rt=retain? d=input_decl_list? TOK_END_VAR
    {{
        bool bRetain = $rt.ctx != nullptr &&
            ( $rt.tokid == stparser::TOK_RETAIN );
        if( $d.ctx != nullptr )
        {
            auto pParser =
                static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            stc::var_decl::BuildStVarDeclsForCurrentPou(
                pCtx, $d.pList, CStVarDeclNode::vcInput,
                false, bRetain, false );
        }
    }}
    ;

input_decl_list returns [ ObjPtr pList ]
    : ( d+=input_decl semicolons )+
    {{
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                $pList, p->pElemInfo );
        }
    }}
    ;

input_decl returns [ ObjPtr pElemInfo ]
    : vdi=var_decl_init
    {{ $pElemInfo = $vdi.pElemInfo; }}
    | lvd=loc_var_decl
    {{ $pElemInfo = $lvd.pElemInfo; }}
    | array_conform_decl
    ;

output_decls
    : TOK_VAR_OUTPUT rt=retain? d=output_decl_list? TOK_END_VAR
    {{
        bool bRetain = $rt.ctx != nullptr &&
            ( $rt.tokid == stparser::TOK_RETAIN );
        if( $d.ctx != nullptr )
        {
            auto pParser =
                static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            stc::var_decl::BuildStVarDeclsForCurrentPou(
                pCtx, $d.pList,
                CStVarDeclNode::vcOutput,
                false, bRetain, false );
        }
    }}
    ;

output_decl_list returns [ ObjPtr pList ]
    : ( d+=output_decl semicolons )+
    {{
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                $pList, p->pElemInfo );
        }
    }}
    ;

output_decl returns [ ObjPtr pElemInfo ]
    : d=input_decl
    { $pElemInfo = $d.pElemInfo; }
    ;

setter_or_getter
    : TOK_PROPERTY_SET
    | TOK_PROPERTY_GET
    ;

opt_override returns [ bool bOverride ]
    : /* empty */
    { $bOverride = false; }
    | TOK_OVERRIDE
    { $bOverride = true; }
    ;

property_var_decl
    : func_var_decls
    | temp_var_decls
    ;

// ============================================================
// Function Declaration
// ============================================================

func_decl returns [ ObjPtr pDecl ]
    : TOK_FUNCTION intro=opt_internal name=derived_func_name
      dta=opt_data_type_access
      udl=using_directive_list?
      {{
          auto pParser =
              static_cast< CStParser* >( this );
          auto pCtx = pParser->GetParseContext();
          auto& ost = pCtx->m_oSymTab;

          ObjPtr pObj;
          pObj.NewObj( clsid( CStFunctionDecl ) );
          auto pfb = ( CStFunctionDecl* )pObj;
          std::string strName = $name.ctx->getText();
          pfb->m_iTypeId = stparser::TOK_FUNCTION;
          pfb->m_iDirectType = stparser::TOK_FUNCTION;
          pfb->m_bInternal =
              ( $intro.ctx->TOK_INTERNAL() != nullptr );

          if( !$dta.pDataInfo.IsEmpty() )
          {
              pfb->m_bReturn = true;
              ObjPtr pTypeNode;
              gint32 ret = type_decl::BuildStTypeNode(
                  $dta.pDataInfo, pTypeNode, pCtx ); 
              if( SUCCEEDED( ret ) )
                  pfb->m_pReturnType = pTypeNode;
              else if( ERROR( ret ) )
              {
                  pCtx->LogError( $dta.start,
                      "Error: unexpected error '%s'(%d)",
                      $dta.ctx->getText(), ret );
              }
          }
          USINGS_ARR vecUsings;
          if( $udl.ctx != nullptr )
              vecUsings = $udl.vecUsings;
          pfb->m_vecUsings = vecUsings;

          // declare the FB before its members are parsed, so
          // THIS/SUPER and forward references can bind while
          // the POU scope is current
          auto pSym = ost.DeclareScopeOwner(
              symFunction, scopePou,
              strName, pObj, vecUsings );
          if( pSym.IsEmpty() )
          {
              pCtx->LogError( $name.start,
                  "Error: '%s' already defined",
                  strName.c_str() );
              // keep the members out of the enclosing scope
              ost.PushScope( scopePou, strName );
          }
          else
          {
              pfb->m_pSymbol = pSym;
          }
          $pDecl = pObj;
      }}
      func_var_decls_set*
      body=func_body
      TOK_END_FUNCTION
      {{
          auto pParser =
              static_cast< CStParser* >( this );
          auto pCtx = pParser->GetParseContext();
          auto& ost = pCtx->m_oSymTab;
          auto pfb = ( CStFunctionDecl* )$pDecl;
          if( pfb != nullptr )
          {
              auto pSym = pfb->m_pSymbol;
              if( pSym != nullptr )
                  pSym->SetTokens( $TOK_FUNCTION,
                      $TOK_END_FUNCTION);

              pfb->m_pStmtList = $body.pStmtList;
              gint32 ret = pfb->ResolveSymbol(
                  pCtx, symFunction );
              if( ret == -ENOENT )
              {
                  ret = ost.AddUnsolved( $pDecl,
                  ([]( ObjPtr& pObj, void* pctx )->gint32
                  {
                      gint32 ret = 0;
                      auto pCtx = reinterpret_cast
                          < CStParseContext* >( pctx );
                      auto& ost = pCtx->m_oSymTab;
                      auto pfb = ( CStFunctionDecl* )pObj;
                      auto pSym = pfb->m_pSymbol;
                      if( pSym )
                      {
                          auto pScope =
                              ObjPtr( pSym->m_pDefScope );
                          if( !pScope.IsEmpty() )
                           {
                               ost.PushScope( pScope );
                               ret = pfb->ResolveSymbol(
                                   pctx, symFunction );
                               ost.PopScope();
                           }
                       }
                       else
                       {
                           ret = -EFAULT;
                       }
                       return ret;
                   }), pSym );
                }
                ost.PopScope();
            }
        }}
      ;

opt_internal
    : /* empty */
    | TOK_INTERNAL
    ;

func_var_decls_set
    : io_var_decls
    | func_var_decls
    | temp_var_decls
    ;

func_body returns [ ObjPtr pStmtList ]
    : d=stmt_list
    { $pStmtList = $d.pStmtList; }
//  | ladder_diagram
//  | fb_diagram
//  | other_languages
    ;

// ============================================================
// Type Declaration
// ============================================================

data_type_decl
    : TOK_TYPE
    {
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        auto& ost = pCtx->m_oSymTab;
        ObjPtr pObj;
        pObj.NewObj( clsid( CStDataTypeDeclNode ) );
        auto pdtd = ( CStDataTypeDeclNode* )pObj;
        auto pScope = ost.GetCurrentScope();
        pdtd->m_pScope = pScope;
    }
    opt_internal
    (uds = using_directive_list
    {{
        pdtd->m_vecUsings = $uds.vecUsings;
        auto ret = pdtd->ResolveUsingNs( pCtx );
        if( ERROR( ret ) )
        {
            ost.AddUnsolved( pObj,
            ([]( ObjPtr& pObj, void* pctx )->gint32
            {
                auto pdtd = ( CStDataTypeDeclNode* )pObj;
                return pdtd->ResolveUsingNs( pctx );
            }));
        }
        else
        {
            pScope->PushUsingArr( pdtd->m_vecUsings );
            pdtd->m_bPushed = true;
        }
    }})?
    tds = type_decls
    {
        auto& vecDecls = $tds.vecTypeDecls;
        for( auto& pType : vecDecls )
        {
            CStTypeDeclNode* ptd = pType;             
            if( !ptd || ptd->IsSymbolResolved() )
                continue;
            ptd->m_pDtd = pObj;
        }
    }
    TOK_END_TYPE
    {
        if( pdtd->m_bPushed )
        {
            pScope->PopUsingArr();
            pdtd->m_bPushed = false;
        }
    }
    ;

type_decls returns [ std::vector< ObjPtr > vecTypeDecls ]
    : first=type_decl
    {
        if (!$first.pTypeDecl.IsEmpty())
            $vecTypeDecls.push_back($first.pTypeDecl);
    }
    ( semicolons rest+=type_decl 
    {
        auto* pCtx = $rest.back();
        if (pCtx != nullptr && !pCtx->pTypeDecl.IsEmpty())
            $vecTypeDecls.push_back(pCtx->pTypeDecl);
    })*
    opt_semicolons
    ;

type_decl returns [ ObjPtr pTypeDecl ]
    : st = simple_type_decl
    {
        ResolveTypeDecl( $st.pTypeDecl,
            GET_PARSER()->GetParseContext() );
    }
    | subt = subrange_type_decl
    {
        ResolveTypeDecl( $subt.pTypeDecl,
            GET_PARSER()->GetParseContext() );
    }
    | et = enum_type_decl
    {
        ResolveTypeDecl( $et.pTypeDecl,
            GET_PARSER()->GetParseContext() );
    }
    | nt = namedval_type_decl
    {
        ResolveTypeDecl( $nt.pTypeDecl,
            GET_PARSER()->GetParseContext() );
    }
    | at = array_type_decl
    {
        ResolveTypeDecl( $at.pTypeDecl,
            GET_PARSER()->GetParseContext() );
    }
    | stru = struct_type_decl_init
    {
        ResolveTypeDecl( $stru.pTypeDecl,
            GET_PARSER()->GetParseContext() );
    }
    | str = string_type_decl
    {
        ResolveTypeDecl( $str.pTypeDecl,
            GET_PARSER()->GetParseContext() );
    }
    | rt = ref_type_decl
    {
        ResolveTypeDecl( $rt.pTypeDecl,
            GET_PARSER()->GetParseContext() );
    }
    | ambt = ambiguous_type_decl
    {
        ResolveTypeDecl( $ambt.pTypeDecl,
            GET_PARSER()->GetParseContext() );
    }
    ;

simple_type_decl returns [ ObjPtr pTypeDecl ]
    : st=simple_type_name TOK_COLON si=simple_spec_init
    {
        gint32 ret = 0;
        do{
            auto pParser = GET_PARSER();
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            ObjPtr pNode;
            ret = stc::type_decl::BuildStSimpleTypeNode(
                $si.pTypeInfo, pNode );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $si.start,
                    "Unknown type:'%s'(%d).",
                    $si.ctx->spec->getText().c_str(),
                    ret );
                break;
            }

            RegStObj( pNode );
            CStTypeDeclNode* ptd = pNode;

            SymPtr pSym;
            ret = ost.Declare( $st.ctx->getText(),
                symDataType, pNode, pSym,
                ptd->m_oTypeRef.first,
                ( CStVarDeclNode::enumVarCategory )0 );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $st.start,
                    "Error: '%s' already defined",
                    $st.ctx->getText().c_str() );
                break;
            }
            pSym->SetTokens( $st.start, $si.stop );
            pSym->m_hDeclNode = ptd->GetHandle();
            ptd->m_pSymbol = pSym;
            $pTypeDecl = pNode;

        }while( 0 );
    }
    ;

simple_spec_init returns [ ObjPtr pTypeInfo ]
    : spec=simple_spec ( TOK_ASSIGN expr=const_expr )?
    {
        
        $pTypeInfo = $spec.pTypeInfo;
        CParamList oParams(
            ( IConfigDb* )$pTypeInfo );
        if( $expr.ctx != nullptr )
            oParams.SetObjPtr(
                propStTypeInit, $expr.pExpr );
    }
    ;

simple_spec returns [ ObjPtr pTypeInfo ]
    : etn = elem_type_name
    {{ 
        if( $etn.pTypeInfo.IsEmpty() )
        {
            CParamList oParams;
            oParams.Push( $etn.ctx->getText() );
            oParams.Push(
                ( guint32 )$etn.start->getType() );

            oParams.SetIntProp(
                propStRuleId, RuleElem_type_name );
            $pTypeInfo = oParams.GetCfg();
        }
        else
        {
            $pTypeInfo = $etn.pTypeInfo;
        }
    }}
    | sta = simple_type_access
    {{ 
        CParamList oParams;
        oParams.Push( $sta.ctx->getText() );
        oParams.Push(
            ( guint32 )RuleDerived_type_access );
        oParams.SetIntProp(
            propStRuleId, RuleSimple_type_access );
        $pTypeInfo = oParams.GetCfg();
    }}
    ;

date_type_name
    : TOK_TIME_TYPE
    | TOK_LTIME_TYPE
    ;

time_type_name
    : TOK_DATE_TYPE
    | TOK_LDATE_TYPE
    ;

elem_type_name returns [ ObjPtr pTypeInfo ]
    : numeric_type_name
    | bit_str_type_name
    | string_spec
    { $pTypeInfo = $string_spec.pTypeInfo; }
    | date_type_name
    | time_type_name
    ;

string_simple_type
    : TOK_STRING_TYPE
    | TOK_WSTRING_TYPE 
    | TOK_USTRING_TYPE
    | TOK_CHAR_TYPE
    | TOK_WCHAR_TYPE
    | TOK_UCHAR_TYPE
    ;

simple_type_name
    : identifier 
    ;

simple_type_access
    : instance_path
    ;

subrange_type_decl returns [ ObjPtr pTypeDecl ]
    : stn=subrange_type_name TOK_COLON si=subrange_spec_init
    {
        gint32 ret = 0;
        do{
            auto pParser = GET_PARSER();
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            ObjPtr pNode;
            ret = stc::type_decl::BuildStSubrangeTypeNode(
                $si.pTypeInfo, pNode );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $si.start,
                    "Unknown type:'%s'(%d).",
                    $si.ctx->getText().c_str(), ret );
                break;
            }

            RegStObj( pNode );
            CStTypeDeclNode* ptd = pNode;

            SymPtr pSym;
            ret = ost.Declare( $stn.ctx->getText(),
                symDataType, pNode, pSym,
                ptd->m_oTypeRef.first,
                ( CStVarDeclNode::enumVarCategory )0 );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $stn.start,
                    "Error: '%s' already defined",
                    $stn.ctx->getText().c_str() );
                break;
            }
            pSym->SetTokens( $stn.start, $si.stop );
            pSym->m_hDeclNode = ptd->GetHandle();
            ptd->m_pSymbol = pSym;
            $pTypeDecl = pNode;

        }while( 0 );
    }
    ;

subrange_spec returns [ ObjPtr pTypeInfo ]
    : itn=int_type_name TOK_LPAREN sr=subrange TOK_RPAREN
    {
        CParamList oParams;
        oParams.Push( $itn.ctx->getText() );
        oParams.Push( ( guint32 )$itn.start->getType() );
        if( !$sr.pSubrange.IsEmpty() )
            oParams.SetObjPtr(
                propStTypeData, $sr.pSubrange );
        oParams.SetIntProp(
            propStRuleId, RuleSubrange_spec );
        $pTypeInfo = oParams.GetCfg();
    }
    | sta=subrange_type_access
    {
        CParamList oParams;
        oParams.Push( $sta.ctx->getText() );
        oParams.Push(
            ( guint32 )RuleDerived_type_access );
        oParams.SetIntProp(
            propStRuleId, RuleSubrange_type_access );
        $pTypeInfo = oParams.GetCfg();
    }
    ;

subrange_type_access
    : instance_path
    ;

subrange_spec_init returns [ ObjPtr pTypeInfo ]
    : sp=subrange_spec ( TOK_ASSIGN iv=TOK_INT )?
    {
        $pTypeInfo = $sp.pTypeInfo;
        if( $iv != nullptr )
        {
            CParamList oParams(
                ( IConfigDb* )$pTypeInfo );
            auto pr = ParseStNumericLiteral(
                $iv.text.c_str(), stparser::TOK_INT );
            if( pr.second.IsEmpty() )
            {
                auto pParser = GET_PARSER();
                pParser->GetParseContext()->LogError(
                    $iv, "Invalid initial value '%s'.",
                    $iv.text.c_str() );
            }
            else
            {
                ObjPtr pInit;
                pInit.NewObj(
                    clsid( CStConstValueNode ) );
                CStConstValueNode* pc = pInit;
                pc->m_oValue = pr;
                pc->m_oValue = { pr.first,
                     Variant( pr.second ) };
                pc->SetTokens( $iv, $iv );
                oParams.SetObjPtr(
                    propStTypeInit, pInit );
            }
        }
    }
    ;

subrange_type_name
    : identifier
    ;

int_type_name
    : signed_int_name
    | unsigned_int_name
    ;

subrange returns [ ObjPtr pSubrange ]
    : s=const_expr TOK_RANGE e=const_expr
    {
        ObjPtr pNode;
        gint32 ret = pNode.NewObj(
            clsid( CStSubrangeNode ) );
        if( SUCCEEDED( ret ) )
        {
            CStSubrangeNode* psr = pNode;
            psr->m_pStart = $s.pExpr;
            psr->m_pEnd = $e.pExpr;
            $pSubrange = pNode;
        }
    }
    ;

enum_type_name
    : identifier
    ;

enum_type_decl returns [ ObjPtr pTypeDecl ]
    : etn = enum_type_name TOK_COLON si = enum_spec_init
    {
        gint32 ret = 0;
        do{
            auto pParser = GET_PARSER();
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            ObjPtr pNode;
            ret = stc::type_decl::BuildStEnumTypeNode(
                $si.pTypeInfo, $etn.ctx->getText().c_str(),
                pNode );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $si.start,
                    "Unknown type:'%s'(%d).",
                    $si.ctx->getText().c_str(), ret );
                break;
            }

            RegStObj( pNode );
            CStTypeDeclNode* ptd = pNode;
            CStEnumTypeDeclNode* petd = pNode;

            // the value list is still needed to declare the
            // individual enum-value symbols
            ObjPtr pTypeData;
            {
                CParamList initInfo(
                    ( IConfigDb* )$si.pTypeInfo );
                initInfo.GetObjPtr(
                    propStTypeData, pTypeData );
            }

            SymPtr pSym;
            ret = ost.Declare( $etn.ctx->getText(),
                symDataType, pNode, pSym,
                ptd->m_oTypeRef.first,
                ( CStVarDeclNode::enumVarCategory )0 );
            if( ERROR( ret ) )
                break;
            pSym->SetTokens( $etn.start, $si.stop );
            pSym->m_hDeclNode = ptd->GetHandle();
            ptd->m_pSymbol = pSym;

            $pTypeDecl = pNode;

            // declare the symbols for each each value
            if( pTypeData.IsEmpty() )
                break;
            ObjVecPtr pvecValues = pTypeData;
            if( pvecValues.IsEmpty() )
                break;
            auto& vecValues = ( *pvecValues )();
            for( auto pVal : vecValues )
            {
                CCfgOpener oCfg( ( IConfigDb* )pVal );
                stdstr strName;
                oCfg.GetStrProp( 0, strName );
                if( strName.empty() )
                    continue;
                SymPtr pValSym;
                ret = ost.Declare( strName,
                    symEnumValue, pNode, pValSym,
                    ptd->m_oTypeRef.first,
                    ( CStVarDeclNode::enumVarCategory )0 );
                if( ERROR( ret ) )
                    break;

                // record the value for reference resolution
                petd->m_vecValNames.push_back( strName );
                petd->m_vecValSyms.push_back( pValSym );

                pValSym->m_hDeclNode = ptd->GetHandle();
                antlr4::Token *pStart = nullptr;
                antlr4::Token *pStop = nullptr;
                oCfg.GetIntPtr( 1, ( guint32*& )pStart );
                oCfg.GetIntPtr( 2, ( guint32*& )pStop );
                if( pStart && pStop )
                    pValSym->SetTokens( pStart, pStop );
            }

        }while( 0 );
    }
    ;

enum_spec_init returns [ ObjPtr pTypeInfo ]
    : TOK_LPAREN ( id1=identifier ( TOK_COMMA idRest+=identifier )* ) TOK_RPAREN ( TOK_ASSIGN initval=enum_value )?
    {
        ObjVecPtr pvecIds( true );
        CCfgOpener oCfg;
        oCfg.SetStrProp( 0, $id1.ctx->getText() );
        oCfg.SetIntPtr( 1, ( guint32* )$id1.start );
        oCfg.SetIntPtr( 2, ( guint32* )$id1.stop );

        ( *pvecIds )().push_back(
            ObjPtr( oCfg.GetCfg() ) );

        for( auto& elem : $idRest )
        {
            CCfgOpener oCfg1;
            oCfg1.SetStrProp( 0, elem->getText() );
            oCfg1.SetIntPtr( 1, ( guint32* )elem->start );
            oCfg1.SetIntPtr( 2, ( guint32* )elem->stop );
            ( *pvecIds )().push_back(
                ObjPtr( oCfg1.GetCfg() ) );
        }

        CCfgOpener oCfg2;
        oCfg2.SetObjPtr( propStTypeData, pvecIds );
        if( $initval.ctx )
            oCfg2.SetObjPtr(
                propStTypeInit, $initval.pNode );
        $pTypeInfo = oCfg2.GetCfg();
    }
    ;

enum_value returns [ ObjPtr pNode ]
    : ( eta=enum_type_access TOK_PUNC )? val=identifier
    {
        stdstr strQualified;
        if( $eta.ctx )
            strQualified = $eta.ctx->getText();
        ObjPtr pNode;
        pNode.NewObj( clsid( CStEnumValueRef ) );
        CStEnumValueRef* pVal = pNode;
        pVal->m_strQualified = strQualified;
        pVal->m_strValue = $val.ctx->getText();
        pVal->SetTokens( $eta.start, $val.stop );
        $pNode = pNode;
    }
    ;

enum_type_access
    : instance_path
    ;

namedval_type_name
    : identifier
    ;

namedval_type_decl returns [ ObjPtr pTypeDecl ]
    : ntn=namedval_type_name TOK_COLON nvt=namedval_type si=namedval_spec_init
    {
        gint32 ret = 0;
        do{
            auto pParser = GET_PARSER();
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            ObjPtr pNode;
            ret = stc::type_decl::BuildStNamedvalTypeNode(
                $si.pTypeInfo, $ntn.ctx->getText().c_str(),
                pNode );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $si.start,
                    "Unknown type:'%s'(%d).",
                    $si.ctx->getText().c_str(), ret );
                break;
            }

            RegStObj( pNode );
            CStNamedvalTypeDeclNode* pntd = pNode;
            CStTypeDeclNode* ptd = pNode;
            stdstr strBaseType = $nvt.ctx->getText();

            // the value list is still needed to declare the
            // individual named-value symbols
            ObjPtr pTypeData;
            ObjPtr pTypeInit;
            {
                CParamList initInfo(
                    ( IConfigDb* )$si.pTypeInfo );
                initInfo.GetObjPtr(
                    propStTypeData, pTypeData );
                initInfo.GetObjPtr(
                    propStTypeInit, pTypeInit );
            }

            CStAstNodeBase* pAst = pTypeInit;
            if( pAst )
                pAst->SetParent( pntd );

            SymPtr pSym;
            ret = ost.Declare( $ntn.ctx->getText(),
                symDataType, pNode, pSym, strBaseType,
                ( CStVarDeclNode::enumVarCategory )0 );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $ntn.start,
                    "Error: '%s' already defined",
                    $ntn.ctx->getText().c_str() );
                break;
            }
            pSym->SetTokens( $ntn.start, $si.stop );
            pSym->m_hDeclNode = ptd->GetHandle();
            ptd->m_pSymbol = pSym;

            $pTypeDecl = pNode;

            // declare the symbols for each named value
            if( pTypeData.IsEmpty() )
                break;
            ObjVecPtr pvecValues = pTypeData;
            if( pvecValues.IsEmpty() )
                break;

            for( auto pVal : ( *pvecValues )() )
            {
                CCfgOpener oCfg( ( IConfigDb* )pVal );
                stdstr strName;
                oCfg.GetStrProp( 0, strName );
                if( strName.empty() )
                    continue;

                ObjPtr pInitExpr;
                oCfg.GetObjPtr( 3, pInitExpr );

                SymPtr pValSym;
                ret = ost.Declare( strName,
                    symNamedValue, pNode, pValSym,
                    ptd->m_oTypeRef.first,
                    ( CStVarDeclNode::enumVarCategory )0 );
                if( ERROR( ret ) )
                {
                    pCtx->LogError( $ntn.start,
                        "Error: value '%s' already defined",
                        strName.c_str() );
                    continue;
                }

                // record the value for reference resolution
                pntd->m_vecValNames.push_back( strName );
                pntd->m_vecValInit.push_back( pInitExpr );
                pntd->m_vecValSyms.push_back( pValSym );

                antlr4::Token* pStart = nullptr;
                antlr4::Token* pStop = nullptr;
                oCfg.GetIntPtr( 1, ( guint32*& )pStart );
                oCfg.GetIntPtr( 2, ( guint32*& )pStop );
                if( pStart && pStop )
                    pValSym->SetTokens( pStart, pStop );
                pValSym->m_hDeclNode = pntd->GetHandle();

                CStAstNodeBase* pAst = pInitExpr;
                if( pAst )
                    pAst->SetParent( pntd );
            }

        }while( 0 );
    }
    ;

namedval_type
    :int_type_name
    | multibits_type_name
    ;

namedval_spec_init returns [ ObjPtr pTypeInfo ]
    : TOK_LPAREN sl=namedval_spec_list TOK_RPAREN ( TOK_ASSIGN init=const_expr )?
    {
        CCfgOpener oCfg;
        if( !$sl.pValues.IsEmpty() )
            oCfg.SetObjPtr( propStTypeData, $sl.pValues );
        if( $init.ctx )
            oCfg.SetObjPtr( propStTypeInit, $init.pExpr );
        $pTypeInfo = oCfg.GetCfg();
    }
    ;

namedval_spec_list returns [ ObjVecPtr pValues ]
    : v+=namedval_spec ( TOK_COMMA v+=namedval_spec )*
    {
        $pValues.NewObj();
        for( auto& pe : $v )
        {
            if( pe != nullptr && !pe->pValue.IsEmpty() )
                ( *$pValues )().push_back( pe->pValue );
        }
    }
    ;

namedval_spec returns [ ObjPtr pValue ]
    : idn=identifier TOK_ASSIGN ce=const_expr
    {
        CCfgOpener oCfg;
        // 0: name, 1/2: source tokens, 3: initial value expression
        oCfg.SetStrProp( 0, $idn.ctx->getText() );
        oCfg.SetIntPtr( 1, ( guint32* )$idn.start );
        oCfg.SetIntPtr( 2, ( guint32* )$idn.stop );
        oCfg.SetObjPtr( 3, $ce.pExpr );
        $pValue = oCfg.GetCfg();
    }
    ;

namedval_value returns [ ObjPtr pNode ]
    : ( nta=namedval_type_access TOK_PUNC )? val=identifier
    {
        stdstr strQualified;
        if( $nta.ctx )
            strQualified = $nta.ctx->getText();
        ObjPtr pNode;
        pNode.NewObj( clsid( CStNamedvalValueRef ) );
        CStNamedvalValueRef* pVal = pNode;
        pVal->m_strQualified = strQualified;
        pVal->m_strValue = $val.ctx->getText();
        pVal->SetTokens( $nta.start, $val.stop );
        RegStObj( pNode );
        $pNode = pNode;
    }
    ;

namedval_type_access
    : instance_path
    ;
    
array_type_decl returns [ ObjPtr pTypeDecl ]
    : atn=array_type_name TOK_COLON asi=array_spec_init
    {
        gint32 ret = 0;
        do{
            auto pParser =
                static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            ObjPtr pNode;
            ret = stc::type_decl::BuildStArrayTypeNode(
                $asi.pTypeInfo, pNode );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $asi.start,
                    "Unknown type:'%s'(%d).",
                    $asi.ctx->spec->getText().c_str(), ret );
                break;
            }

            CStTypeDeclNode* ptd = pNode;

            SymPtr pSym;
            ret = ost.Declare( $atn.text,
                symDataType, pNode, pSym,
                ptd->m_oTypeRef.first,
                ( CStVarDeclNode::enumVarCategory )0 );
            if( ERROR( ret ) )
                break;
            pSym->SetTokens( $atn.start, $asi.stop );
            ptd->m_pSymbol = pSym;
            $pTypeDecl = pNode;

        }while( 0 );
    }
    ;

array_spec_init returns [ ObjPtr pTypeInfo ]
    : spec=array_spec (TOK_ASSIGN ai=array_init)?
    {
        $pTypeInfo = $spec.pTypeInfo;
        CParamList oParams(
            ( IConfigDb* )$pTypeInfo );
        // The array initializer is not built yet, keep
        // the slot consistently as simple_spec_init
        // does.
        if( $ai.ctx )
        {
            oParams.SetObjPtr(
                propStTypeInit, $ai.pTypeInit );
        }
    }
    ;

array_spec returns [ ObjPtr pTypeInfo ]
    : TOK_ARRAY TOK_LBRACKET rl=range_list TOK_RBRACKET
      TOK_OF dta=data_type_access
    {
        CParamList oParams;
        CParamList oDtaInfo(
            ( IConfigDb* )$dta.pDataInfo );
        
        oParams.Push( "ARRAY" );
        oParams.Push( stparser::TOK_ARRAY );
        oParams.SetObjPtr( 
            propStElemTypeInfo, $dta.pDataInfo );

        if( !$rl.pRangeList.IsEmpty() )
            oParams.SetObjPtr(
                propStTypeData, $rl.pRangeList );
        oParams.SetIntProp( propStRuleId,
            RuleArray_spec );
        $pTypeInfo = oParams.GetCfg();
    }
    | ata=array_type_access
    {
        CParamList oParams;
        oParams.Push( $ata.ctx->getText() );
        oParams.Push(
            ( guint32 )RuleDerived_type_access );
        oParams.SetIntProp( propStRuleId,
            RuleArray_type_access );
        $pTypeInfo = oParams.GetCfg();
    }
    ;

array_type_access
    : instance_path
    ;

array_var_decl_init returns [ ObjPtr pVarInfo ]
    : vl=variable_list TOK_COLON asi=array_spec_init
    {{
         CParamList oElemInfo;
         oElemInfo.Push( $vl.pvecNames );
         oElemInfo.SetIntProp(
            propStRuleId, RuleArray_var_decl_init );
         oElemInfo.SetObjPtr(
            propStTypeData, $asi.pTypeInfo );
         oElemInfo.SetIntPtr(
            4, ( guint32* )$vl.start );
         oElemInfo.SetIntPtr(
            5, ( guint32* )$asi.stop );
        $pVarInfo = oElemInfo.GetCfg();
    }}
    ;

range_list returns [ ObjPtr pRangeList ]
    : first=subrange ( TOK_COMMA rest+=subrange )*
    {
        ObjPtr pList;
        gint32 ret = pList.NewObj(
            clsid( CStSubrangeListNode ) );
        if( SUCCEEDED( ret ) )
        {
            CStSubrangeListNode* prl = pList;
            if( !$first.pSubrange.IsEmpty() )
                prl->m_vecRanges.push_back(
                    $first.pSubrange );
            for( size_t i = 0;
                i < $rest.size(); i++ )
            {
                auto* pCtx = $rest[ i ];
                if( pCtx == nullptr ||
                    pCtx->pSubrange.IsEmpty() )
                    continue;
                prl->m_vecRanges.push_back(
                    pCtx->pSubrange );
            }
            $pRangeList = pList;
        }
    }
    ;

array_init returns [ ObjPtr pTypeInit ]
    : TOK_LBRACKET al=array_elem_init_list TOK_RBRACKET
    {  $pTypeInit = $al.pElemList; }
    ;

array_elem_init_list returns [ ObjPtr pElemList ]
    : e+=array_elem_init ( TOK_COMMA e+=array_elem_init )*
    {{
        ObjPtr pNode;
        pNode.NewObj( clsid( CStArrayInitNode ) );
        CStArrayInitNode* pai = pNode;
        for( auto* pe : $e )
        {
            if( pe != nullptr && !pe->pElemInit.IsEmpty() )
                pai->m_vecValues.push_back( pe->pElemInit );
        }
        $pElemList = pNode;
    }}
    ;

array_elem_init returns [ ObjPtr pElemInit ]
    : v=array_elem_init_value
    {  $pElemInit = $v.pElemInit; }
    | cnt=TOK_INT TOK_LPAREN al=array_elem_init_list TOK_RPAREN
    {{
        auto pParser = static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();

        guint64 qwCount = 0;
        bool bValid = false;
        auto pr = ParseStNumericLiteral(
            $cnt.text.c_str(), stparser::TOK_INT );
        if( !pr.second.IsEmpty() )
        {
            CCfgOpener oCfg( ( IConfigDb* )pr.second );
            oCfg.GetQwordProp( propStNumValue, qwCount );
            bValid = ( qwCount <= 0x7fffffffULL );
        }

        if( !bValid )
        {
            pCtx->LogError( $cnt,
                "Invalid repeat count '%s'.",
                $cnt.text.c_str() );
        }
        else
        {
            ObjPtr pNode;
            pNode.NewObj( clsid( CStArrayRepeatNode ) );
            CStArrayRepeatNode* prst = pNode;
            prst->m_iCount = ( gint32 )qwCount;
            prst->m_pElement = $al.pElemList;
            $pElemInit = pNode;
        }
    }}
    ;

array_elem_init_value returns [ ObjPtr pElemInit ]
    : ce=const_expr
    {  $pElemInit = $ce.pExpr; }
    // SPEC Bug: enum_value is already covered by const_expr
    // | enum_value
    | si=struct_init
    { $pElemInit = $si.pTypeInit; }
    | ai=array_init
    {  $pElemInit = $ai.pTypeInit; }
    ;

struct_type_decl returns [ ObjPtr pTypeInfo ]
    : stn=struct_type_name TOK_COLON sd=struct_decl
    {
        gint32 ret = 0;
        do{
            auto pParser =
                static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            ObjPtr pNode;
            ret = stc::type_decl::BuildStStructTypeNode(
                $sd.pTypeInfo, pNode, pCtx );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $sd.start,
                    "Unknown type:'%s'(%d).",
                    $sd.ctx->getText().c_str(), ret );
                break;
            }

            CStTypeDeclNode* ptd = pNode;

            SymPtr pSym;
            ret = ost.Declare( $stn.text,
                symDataType, pNode, pSym,
                ptd->m_oTypeRef.first,
                ( CStVarDeclNode::enumVarCategory )0 );
            if( ERROR( ret ) )
                break;
            pSym->SetTokens( $stn.start, $sd.stop );
            ptd->m_pSymbol = pSym;
            $pTypeInfo = pNode;

        }while( 0 );
    };

struct_type_decl_init returns [ ObjPtr pTypeDecl ]
    : stn=struct_type_name TOK_COLON sd=struct_spec
    {
        gint32 ret = 0;
        do{
            auto pParser =
                static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            ObjPtr pNode;
            ret = stc::type_decl::BuildStStructTypeNode(
                $sd.pTypeInfo, pNode, pCtx );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $sd.start,
                    "Unknown type:'%s'(%d).",
                    $sd.ctx->getText().c_str(), ret );
                break;
            }

            CStTypeDeclNode* ptd = pNode;

            SymPtr pSym;
            ret = ost.Declare( $stn.text,
                symDataType, pNode, pSym,
                ptd->m_oTypeRef.first,
                ( CStVarDeclNode::enumVarCategory )0 );
            if( ERROR( ret ) )
                break;
            pSym->SetTokens( $stn.start, $sd.stop );
            ptd->m_pSymbol = pSym;
            $pTypeDecl = pNode;

        }while( 0 );
    }
    ;

struct_spec_init returns [ ObjPtr pTypeInfo ]
    : sta=struct_type_access (TOK_ASSIGN si=struct_init)?
    {{
        stdstr strType = $sta.ctx->getText();
        gint32 iType = RuleDerived_type_access;
        CParamList oParams;
        oParams.Push( strType );
        oParams.Push( ( guint32 )iType );
        if( $si.ctx )
        {
            oParams.SetObjPtr(
                propStTypeInit, $si.ctx->pTypeInit );
        }
        $pTypeInfo = oParams.GetCfg();
    }}
    ;

struct_init returns [ ObjPtr pTypeInit ]
    : TOK_LPAREN se=struct_elem_init_list TOK_RPAREN
    {
        ObjPtr pObj;
        pObj.NewObj( clsid( CStStructInitNode ) );
        auto* psin = ( CStStructInitNode* )pObj;
        ObjVecPtr pvec( $se.pElemList );
        if( !pvec.IsEmpty() )
        {
            for( auto& pElem : ( *pvec )() )
            {
                CParamList oElem( ( IConfigDb* )pElem );
                stdstr strName;
                ObjPtr pVal;
                oElem.GetStrProp( 0, strName );
                oElem.GetObjPtr( propStTypeInit, pVal );
                psin->m_vecElemInits.push_back(
                    { strName, pVal } );
            }
        }
        $pTypeInit = pObj;
    }
    ;

struct_elem_init_list returns [ ObjPtr pElemList ]
    : first=struct_elem_init
      (TOK_COMMA rest+=struct_elem_init)*
    {
        ObjVecPtr pvec( true );
        auto& vec = ( *pvec )();
        if( !$first.pElemInit.IsEmpty() )
            vec.push_back( $first.pElemInit );
        for( auto& elem : $rest )
        {
            if( elem == nullptr ||
                elem->pElemInit.IsEmpty() )
                continue;
            vec.push_back( elem->pElemInit );
        }
        if( vec.empty() )
            $pElemList.Clear();
        else
            $pElemList = pvec;
    }
    ;

struct_elem_init returns [ ObjPtr pElemInit ]
    : sen=struct_elem_name TOK_ASSIGN seiv=struct_elem_init_value
    {
        CParamList oElem;
        oElem.Push( $sen.ctx->getText() );
        oElem.SetObjPtr(
            propStTypeInit, $seiv.pElemInit );
        $pElemInit = oElem.GetCfg();
    }
    ;

struct_elem_init_value returns [ ObjPtr pElemInit ]
    : ae=array_elem_init_value
    { $pElemInit = $ae.pElemInit; }
    | rv=ref_value
    { $pElemInit = $rv.pExpr; }
    ;

string_type_decl returns [ ObjPtr pTypeDecl ]
    : stn=string_type_name TOK_COLON si=string_spec_init
    {
        gint32 ret = 0;
        do{
            auto pParser =
                static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            ObjPtr pNode;
            ret = stc::type_decl::BuildStStringTypeNode(
                $si.pTypeInfo, pNode );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $si.start,
                    "Unknown type:'%s'(%d).",
                    $si.ctx->getText().c_str(), ret );
                break;
            }

            RegStObj( pNode );
            CStTypeDeclNode* ptd = pNode;

            SymPtr pSym;
            ret = ost.Declare( $stn.ctx->getText(),
                symDataType, pNode, pSym,
                ptd->m_oTypeRef.first,
                ( CStVarDeclNode::enumVarCategory )0 );
            if( ERROR( ret ) )
                break;
            pSym->SetTokens( $stn.start, $si.stop );
            pSym->m_hDeclNode = ptd->GetHandle();
            ptd->m_pSymbol = pSym;
            $pTypeDecl = pNode;

        }while( 0 );
    }
    ;

string_spec_init returns [ ObjPtr pTypeInfo ]
    : sp=string_spec (TOK_ASSIGN sl=string_literal)?
    {
        CParamList oParams(
            ( IConfigDb* ) $sp.pTypeInfo );
        if( $sl.ctx )
            oParams.SetStrProp(
                propStTypeInit, $sl.ctx->getText() );
        $pTypeInfo = oParams.GetCfg();
    }
    ;

string_type_name
    : identifier
    ;

string_type_access
    : instance_path
    ;

ref_type_name
    : identifier
    ;

ref_type_decl returns [ ObjPtr pTypeDecl ]
    : rtn=ref_type_name TOK_COLON rsi=ref_spec_init 
    {
        gint32 ret = 0;
        do{
            auto pParser =
                static_cast< CStParser* >( this );
            auto pCtx = pParser->GetParseContext();
            auto& ost = pCtx->m_oSymTab;

            ObjPtr pNode;
            ret = stc::type_decl::BuildStRefTypeNode(
                $rsi.pTypeInfo, pNode );
            if( ERROR( ret ) )
            {
                pCtx->LogError( $rsi.start,
                    "Unknown type:'%s'(%d).",
                    $rsi.ctx->rs->getText().c_str(), ret );
                break;
            }

            CStTypeDeclNode* ptd = pNode;

            SymPtr pSym;
            ret = ost.Declare( $rtn.text,
                symDataType, pNode, pSym,
                ptd->m_oTypeRef.first,
                ( CStVarDeclNode::enumVarCategory )0 );
            if( ERROR( ret ) )
                break;
            pSym->SetTokens( $rtn.start, $rsi.stop );
            ptd->m_pSymbol = pSym;
            $pTypeDecl = pNode;

        }while( 0 );
    }
    ;

ref_spec_init returns [ ObjPtr pTypeInfo ]
    : rs=ref_spec (TOK_ASSIGN v=ref_value)?
    {
        CParamList oParams(
            ( IConfigDb* )$rs.pTypeInfo );
        if( $v.ctx )
        {
            CParamList oTypeInit;
            oTypeInit.Push( $v.pExpr );
            oParams.SetObjPtr(
                propStTypeInit, oTypeInit.GetCfg() );
        }
        $pTypeInfo = oParams.GetCfg();
    }
    ;

ref_spec returns [ ObjPtr pTypeInfo ]
    : (tok+=TOK_REF_TO)+ dta=data_type_access
    {
        CParamList oParams;
        oParams.CopyParams(
            ( IConfigDb* )$dta.pDataInfo );
        CParamList oDtaInfo( $dta.pDataInfo );
        ObjPtr pTypeData;
        gint32 ret = oDtaInfo.GetObjPtr(
            propStTypeData, pTypeData );
        if( SUCCEEDED( ret ) )
        {
            CCfgOpener oCfg(
                ( IConfigDb*)pTypeData );
            oCfg.SetIntProp(
                propStRefRank, $tok.size() );
        }
        else
        {
            CParamList oCfg;
            oCfg.SetIntProp(
                propStRefRank, $tok.size() );
            pTypeData = oCfg.GetCfg();
        }
        oParams.SetObjPtr(
            propStTypeData, pTypeData );
        $pTypeInfo = oParams.GetCfg();
    }
    | (tok+=TOK_REF_TO)+ as=array_spec
    {{
        // IEC extension to allow a inline array
        // delaration.
        CParamList oParams;
        oParams.CopyParams(
            ( IConfigDb* )$as.pTypeInfo );
        CParamList oDtaInfo( $as.pTypeInfo );
        ObjPtr pTypeData;
        gint32 ret = oDtaInfo.GetObjPtr(
            propStTypeData, pTypeData );
        if( SUCCEEDED( ret ) )
        {
            CCfgOpener oCfg(
                ( IConfigDb*)pTypeData );
            oCfg.SetIntProp(
                propStRefRank, $tok.size() );
        }
        else
        {
            CParamList oCfg;
            oCfg.SetIntProp(
                propStRefRank, $tok.size() );
            pTypeData = oCfg.GetCfg();
        }
        oParams.SetObjPtr(
            propStTypeData, pTypeData );
        $pTypeInfo = oParams.GetCfg();
    }}
    ;

ref_type_access:
    instance_path
    ;

ref_value returns [ ObjPtr pExpr ]
    : ref_addr
    { $pExpr = $ref_addr.pExpr; }
    | TOK_NULL
    { 
        ObjPtr pObj;
        pObj.NewObj( clsid( CStConstValueNode ) );
        auto psv = ( CStConstValueNode* )pObj;
        psv->m_oValue = { RuleRef_value,
            Variant( ( intptr_t* ) nullptr ) };
        $pExpr = pObj;
    }
    ;

ref_addr returns [ ObjPtr pExpr ]
    : TOK_REF TOK_LPAREN
    ( sv=symbolic_variable | fb=fb_instance_name | cls=class_instance_name )
    {{
        ObjPtr pNode;
        antlr4::Token* pStart = nullptr;
        antlr4::Token* pStop = nullptr;

        if( $sv.ctx )
        {
            pNode = $sv.pExpr;
            pStart = $sv.start;
            pStop = $sv.stop;
        }
        else
        {
            std::string strName;
            if( $fb.ctx )
            {
                strName = $fb.ctx->getText();
                pStart = $fb.start;
                pStop = $fb.stop;
            }
            else if( $cls.ctx )
            {
                strName = $cls.ctx->getText();
                pStart = $cls.start;
                pStop = $cls.stop;
            }

            // trailing carets denote the reference rank
            gint32 iRank = 0;
            size_t dwPos = strName.find( '^' );
            if( dwPos != std::string::npos )
            {
                iRank = ( gint32 )( strName.size() - dwPos );
                strName = strName.substr( 0, dwPos );
            }

            if( !strName.empty() )
            {
                pNode.NewObj( clsid( CStSymbolicVariableRef ) );
                auto psv = ( CStSymbolicVariableRef* )pNode;
                psv->m_strVarName = strName;
                psv->m_iRefRank = iRank;
                RegStObj( pNode );
            }
        }

        auto psv = ( CStSymbolicVariableRef* )pNode;
        if( psv != nullptr )
        {
            psv->m_bRef = true;
            if( pStart && pStop )
                psv->SetTokens( pStart, pStop );
        }
        $pExpr = pNode;
    }}
    TOK_RPAREN
    ;

ref_deref returns [ ObjPtr pExpr ]
    : ref_name caret_list
    {
        ObjPtr pObj;
        pObj.NewObj( clsid( CStSymbolicVariableRef ) );
        auto psv = ( CStSymbolicVariableRef* )pObj;
        psv->m_bRef = true;
        psv->m_iRefRank = $caret_list.iCount;
        psv->m_strVarName = $ref_name.ctx->getText();
        RegStObj( pObj );
        $pExpr = pObj;
    }
    ;

ref_name
    : identifier
    ;

caret_list returns [ int iCount ]
    : TOK_CARET (tc+=TOK_CARET)*
    { $iCount = $tc.size() + 1; }
    ;

ambiguous_type_decl returns [ ObjPtr pTypeDecl ]
    : identifier TOK_COLON instance_path
    ;

spec_type_accesses
    : simple_type_access
    | struct_spec_init
    ;

// ============================================================
// Class Declaration
// ============================================================

class_type_name
    : identifier
    ;

class_decl returns [ ObjPtr pDecl ]
    : TOK_CLASS intro=opt_internal
      cm=class_modifier? name=class_type_name
      udl=using_directive_list?
      ec=extends_clause?
      ic=implements_clause?
      {{
          auto pParser =
              static_cast< CStParser* >( this );
          auto pCtx = pParser->GetParseContext();
          auto& ost = pCtx->m_oSymTab;

          ObjPtr pObj;
          pObj.NewObj( clsid( CStClassDecl ) );
          auto pCls = ( CStClassDecl* )pObj;
          std::string strName = $name.ctx->getText();
          pCls->m_iTypeId = stparser::TOK_CLASS;
          pCls->m_iDirectType = stparser::TOK_CLASS;
          pCls->m_bInternal =
              ( $intro.ctx->TOK_INTERNAL() != nullptr );
          if( $cm.ctx != nullptr )
              pCls->m_eModifier =
                  ( CStFunctionBlockDecl::enumModifier )
                  $cm.iMod;
          if( $ec.ctx != nullptr )
              pCls->m_strExtends = $ec.strBase;
          if( $ic.ctx != nullptr &&
              !$ic.pNames.IsEmpty() )
          {
              StrVecPtr pNames( $ic.pNames );
              if( !pNames.IsEmpty() )
              {
                  for( auto& elem : ( *pNames )() )
                      pCls->m_mapImplements.insert(
                          { elem, nullptr } );
              }
          }

          RegStObj( pObj );

          USINGS_ARR vecUsings;
          if( $udl.ctx != nullptr )
              vecUsings = $udl.vecUsings;
          pCls->m_vecUsings = vecUsings;

          // declare the FB before its members are parsed, so
          // THIS/SUPER and forward references can bind while
          // the POU scope is current
          auto pSym = ost.DeclareScopeOwner(
              symClass, scopePou, strName,
              pObj, vecUsings );
          if( pSym.IsEmpty() )
          {
              pCtx->LogError( $name.start,
                  "Error: '%s' already defined",
                  strName.c_str() );
              // keep the members out of the enclosing scope
              ost.PushScope( scopePou, strName );
          }
          else
          {
              pCls->m_pSymbol = pSym;
              pSym->m_hDeclNode = pCls->GetHandle();
          }
          $pDecl = pObj;
      }}
      class_var_decls_list?
      mpl=method_or_property_list?
      TOK_END_CLASS
      {{
          auto pParser =
              static_cast< CStParser* >( this );
          auto pCtx = pParser->GetParseContext();
          auto& ost = pCtx->m_oSymTab;
          auto pCls = ( CStClassDecl* )$pDecl;
          if( pCls != nullptr )
          {
              auto pSym = pCls->m_pSymbol;
              if( pSym != nullptr )
                  pSym->SetTokens( $TOK_CLASS,
                      $TOK_END_CLASS );

              if( $mpl.ctx )
              {
                  auto& vecMeth = pCls->m_vecMethods;
                  auto& vecProp = pCls->m_vecProperties;
                  for( auto& elem : $mpl.vecMethods )
                  {
                      if( elem->GetClsid() ==
                          clsid( CStMethodDecl ) )
                          vecMeth.push_back( elem );
                      else if( elem->GetClsid() ==
                          clsid( CStPropertyDecl ) )
                          vecProp.push_back( elem );
                  }
              }
              gint32 ret = pCls->ResolveSymbol(
                  pCtx, symClass );
              if( ret == -ENOENT )
              {
                  ret = ost.AddUnsolved( $pDecl,
                  ([]( ObjPtr& pObj, void* pctx )->gint32
                  {
                      gint32 ret = 0;
                      auto pCtx = reinterpret_cast
                          < CStParseContext* >( pctx );
                      auto& ost = pCtx->m_oSymTab;
                       auto pCls = ( CStClassDecl* )pObj;
                       auto pSym = pCls->m_pSymbol;
                       if( pSym )
                       {
                           auto pScope = pSym->m_pDefScope;
                           if( pScope )
                            {
                                ost.PushScope(
                                    ObjPtr( pScope ) );
                                ret = pCls->ResolveSymbol(
                                    pctx, symClass );
                                ost.PopScope();
                            }
                        }
                        else
                        {
                            ret = -EFAULT;
                        }
                        return ret;
                    }), pSym );
                }
                ost.PopScope();
            }
        }}
    ;

class_modifier returns [ gint32 iMod ]
    : TOK_ABSTRACT
    { $iMod = CStFunctionBlockDecl::fbmAbstract; }
    | TOK_FINAL
    { $iMod = CStFunctionBlockDecl::fbmFinal; }
    ;

class_var_decls_list
    : class_var_decls+
    ;

class_var_decls
    : func_var_decls
    | other_var_decls
    ;

class_method_or_property_list
    : ( method_decl | property_decl )+
    ;

// ============================================================
// Interface Declaration
// ============================================================

interface_decl returns [ ObjPtr pDecl ]
    : TOK_INTERFACE intro=opt_internal name=identifier
      udl=using_directive_list?
      ec=interface_extends_clause?
      {{
          auto pParser =
              static_cast< CStParser* >( this );
          auto pCtx = pParser->GetParseContext();
          auto& ost = pCtx->m_oSymTab;

          ObjPtr pObj;
          pObj.NewObj( clsid( CStInterfaceDecl ) );
          auto pIf = ( CStInterfaceDecl* )pObj;
          std::string strName = $name.ctx->getText();
          pIf->m_iTypeId = stparser::TOK_CLASS;
          pIf->m_iDirectType = stparser::TOK_CLASS;
          pIf->m_bInternal =
              ( $intro.ctx->TOK_INTERNAL() != nullptr );

          if( $ec.ctx != nullptr )
          {
              StrVecPtr pvecNames( $ec.pNames );
              auto& vecNames = ( *pvecNames )();
              for( auto& elem : vecNames )
                  pIf->m_mapExtends.insert(
                      { elem, nullptr } );
          }

          RegStObj( pIf );
          USINGS_ARR vecUsings;
          if( $udl.ctx != nullptr )
              vecUsings = $udl.vecUsings;
          pIf->m_vecUsings = vecUsings;

          // declare the FB before its members are parsed, so
          // THIS/SUPER and forward references can bind while
          // the POU scope is current
          auto pSym = ost.DeclareScopeOwner(
              symInterface, scopePou, strName,
              pObj, vecUsings );
          if( pSym.IsEmpty() )
          {
              pCtx->LogError( $name.start,
                  "Error: '%s' already defined",
                  strName.c_str() );
              // keep the members out of the enclosing scope
              ost.PushScope( scopePou, strName );
          }
          else
          {
              pSym->SetTokens($TOK_INTERFACE, $name.stop);
              pIf->m_pSymbol = pSym;
              pSym->m_hDeclNode = pIf->GetHandle();
          }
          $pDecl = pObj;
      }}
      mpl=method_or_property_prototypes?
      TOK_END_INTERFACE
      {{
          auto pParser =
              static_cast< CStParser* >( this );
          auto pCtx = pParser->GetParseContext();
          auto& ost = pCtx->m_oSymTab;
          auto pIf = ( CStInterfaceDecl* )$pDecl;
          if( pIf != nullptr )
          {
              auto pSym = pIf->m_pSymbol;
              if( pSym != nullptr )
                  pSym->SetTokens(
                      $TOK_INTERFACE,
                      $TOK_END_INTERFACE );

              if( $mpl.ctx )
              {
                  auto& vecMeth = pIf->m_vecMethods;
                  auto& vecProp = pIf->m_vecProperties;
                  for( auto& elem : $mpl.vecMethods )
                  {
                      if( elem->GetClsid() ==
                          clsid( CStMethodPrototype ) )
                          vecMeth.push_back( elem );
                      else if( elem->GetClsid() ==
                          clsid( CStPropertyPrototype ) )
                          vecProp.push_back( elem );
                  }
              }
              gint32 ret = pIf->ResolveSymbol(
                  pCtx, symInterface );
              if( ret == -ENOENT )
              {
                  ret = ost.AddUnsolved( $pDecl,
                  ([]( ObjPtr& pObj, void* pctx )->gint32
                  {
                      gint32 ret = 0;
                      auto pCtx = reinterpret_cast
                          < CStParseContext* >( pctx );
                      auto& ost = pCtx->m_oSymTab;
                      auto pIf = ( CStInterfaceDecl* )pObj;
                      auto pSym = pIf->m_pSymbol;
                      if( pSym )
                      {
                          auto pScope = pSym->m_pDefScope;
                          if( pScope )
                           {
                               ost.PushScope(
                                   ObjPtr( pScope ) );
                               ret = pIf->ResolveSymbol(
                                   pctx, symClass );
                               ost.PopScope();
                           }
                       }
                       else
                       {
                           ret = -EFAULT;
                       }
                       return ret;
                   }), pSym );
                }
                ost.PopScope();
            }
        }}
        ;

interface_extends_clause returns [ ObjPtr pNames ]
    : TOK_EXTENDS inl=interface_name_list
    { $pNames = $inl.pNames; }
    ;

method_or_property_prototypes returns [ std::vector< ObjPtr > vecMethods ]
    : d+=method_or_property_prototype+
    {{
        for( auto& elem : $d )
            $vecMethods.push_back( elem->pDecl );
    }}
    ;

method_or_property_prototype returns [ ObjPtr pDecl ]
    : mp=method_prototype
    { $pDecl = $mp.pDecl; }
    | pp=property_prototype
    { $pDecl = $pp.pDecl; }
    ;

method_prototype returns [ ObjPtr pDecl ]
    : TOK_METHOD name=method_name
    dta=opt_data_type_access io_var_decls* TOK_END_METHOD
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        auto& ost = pCtx->m_oSymTab;

        ObjPtr pObj;
        pObj.NewObj( clsid( CStMethodPrototype ) );
        auto ppd = ( CStMethodPrototype* )pObj;
        std::string strName = $name.ctx->getText();
        ppd->m_iTypeId = stparser::TOK_METHOD;
        ppd->m_iDirectType = ppd->m_iTypeId;
        if( !$dta.pDataInfo.IsEmpty() )
        {
            ppd->m_bReturn = true;
            ObjPtr pTypeNode;
            gint32 ret = type_decl::BuildStTypeNode(
                $dta.pDataInfo, pTypeNode, pCtx ); 
            if( SUCCEEDED( ret ) )
                ppd->m_pReturnType = pTypeNode;
            else if( ERROR( ret ) )
            {
                pCtx->LogError( $dta.start,
                    "Error: unexpected error '%s'(%d)",
                    $dta.ctx->getText(), ret );
            }
        }
        auto pSym = ost.DeclareScopeOwner(
            symMethod, scopePou,
            strName, pObj );
        if( pSym.IsEmpty() )
        {
            pCtx->LogError( $name.start,
                "Error: '%s' already defined",
                strName.c_str() );
            // keep the members out of the
            // enclosing scope
            ost.PushScope( scopePou, strName );
        }
        else
        {
            pSym->SetTokens(
                $TOK_METHOD, $TOK_END_METHOD );
            ppd->m_pSymbol = pSym;
        }
        $pDecl = pObj;
        ost.PopScope();
    }}
    ;

property_prototype returns [ ObjPtr pDecl ]
    : sg=setter_or_getter
    name=property_name TOK_COLON
    dta=data_type_access TOK_END_PROPERTY
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        auto& ost = pCtx->m_oSymTab;

        ObjPtr pObj;
        pObj.NewObj( clsid( CStPropertyPrototype ) );
        auto ppd = ( CStPropertyPrototype* )pObj;
        std::string strName = $name.ctx->getText();
        ppd->m_iTypeId = $sg.start->getType();
        ppd->m_iDirectType = ppd->m_iTypeId;

        if( !$dta.pDataInfo.IsEmpty() )
        {
            ppd->m_bReturn = true;
            if( ppd->m_iTypeId ==
                stparser::TOK_PROPERTY_GET )
            {
                ObjPtr pTypeNode;
                gint32 ret = type_decl::BuildStTypeNode(
                    $dta.pDataInfo, pTypeNode, pCtx ); 
                if( SUCCEEDED( ret ) )
                    ppd->m_pReturnType = pTypeNode;
                else if( ERROR( ret ) )
                {
                    pCtx->LogError( $dta.start,
                        "Error: unexpected error '%s'(%d)",
                        $dta.ctx->getText(), ret );
                }
            }
        }
        else
        {
            pCtx->LogError( $dta.start,
                "Error: property '%s' missing type",
                $dta.ctx->getText() );
        }
        RegStObj( pObj );
        auto pSym = ost.DeclareScopeOwner(
            symProperty, scopePou,
            strName, pObj );
        if( pSym.IsEmpty() )
        {
            pCtx->LogError( $name.start,
                "Error: '%s' already defined",
                strName.c_str() );
            // keep the members out of the
            // enclosing scope
            ost.PushScope( scopePou, strName );
        }
        else
        {
            pSym->SetTokens(
                $sg.start, $TOK_END_PROPERTY );
            ppd->m_pSymbol = pSym;
            pSym->m_hDeclNode = ppd->GetHandle();
        }
        $pDecl = pObj;
        ost.PopScope();
    }}
    ;

// ============================================================
// Data Type Access
// ============================================================

data_type_access returns [ ObjPtr pDataInfo ]
    : etn=elem_type_name
    {{
        CParamList oParams;
        oParams.Push($etn.start->getText());
        oParams.Push(( guint32 )
            $etn.start->getType());
        if( !$etn.pTypeInfo.IsEmpty() )
        {
            oParams.SetObjPtr(
                propStTypeData, $etn.pTypeInfo );
        }
        $pDataInfo = oParams.GetCfg();
    }}
    | dta=derived_type_access
    {{
        CParamList oParams;
        oParams.Push($dta.ctx->getText());
        oParams.Push(( guint32)
            RuleDerived_type_access );
        $pDataInfo = oParams.GetCfg();
    }}
    ;

derived_type_access
    : single_elem_type_access
    | array_type_access
    | struct_type_access
    | string_type_access
    | fb_type_access
    | class_type_access
    | ref_type_access
    | interface_type_access
    ;

single_elem_type_access
/*    : simple_type_access
    | subrange_type_access
    | enum_type_access
    */
    :instance_path
    ;

array_type_name
    : identifier
    ;

struct_type_name
    : identifier
    ;

class_type_access
    : instance_path
    ;

// ============================================================
// Access Declarations
// ============================================================

opt_access_decls
    : /* empty */
    | access_decls
    ;

access_decls
    : TOK_VAR_ACCESS access_decl_list TOK_END_VAR
    ;

access_decl_list
    : access_decl TOK_SEMICOLON
    | access_decl_list access_decl TOK_SEMICOLON
    ;

access_decl
    : identifier TOK_COLON access_path
    ;

access_path
    : ( resource_name TOK_DOT )? direct_variable
    | 
    ;

access_direction
    : TOK_READ_ONLY
    | TOK_READ_WRITE
    ;

// ============================================================
// Initialization
// ============================================================

opt_config_init
    : /* empty */
    | config_init
    ;

// ============================================================
// Additional Rules
// ============================================================

variable_list returns [ ObjPtr pvecNames ]
    : vn=variable_name (TOK_COMMA rest+=variable_name)*
    {
        StrVecPtr pvecNames( true );
        auto& vecNames = ( *pvecNames )();
        vecNames.push_back( $vn.ctx->getText() );
        for( auto& elem : $rest )
            vecNames.push_back( elem->getText() );
        $pvecNames = pvecNames;
    }
    ;

struct_type_access
    : instance_path
    ;

locate_at returns [ ObjPtr pAddr ]
    : TOK_AT dv=direct_variable
    { $pAddr = $dv.pAddr; }
    ;

direct_variable returns [ ObjPtr pAddr ]
    : t1=TOK_ABS_ADDR_PERIPHERAL
    {{
        auto pParser = static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        ObjPtr pParsed = stc::ParsePeriAddr( pCtx, $t1 );
        if( !pParsed.IsEmpty() )
        {
            ObjPtr pNode;
            pNode.NewObj( clsid( CStDirectAddressNode ) );
            CStDirectAddressNode* pda = pNode;
            pda->m_strAddress = $t1.text;
            pda->m_eAddrType =
                CStDirectAddressNode::datPeripheral;
            pda->m_pParsed = pParsed;
            if( !pda->m_strAddress.empty() &&
                pda->m_strAddress.back() == '*' )
                pda->m_bPartialAddr = true;
            pda->SetTokens( $t1, $t1 );
            $pAddr = pNode;
        }
    }}
    | t2=TOK_RPCF_ADDR
    {{
        auto pParser = static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        ObjPtr pParsed = stc::ParseRpcfAddr( pCtx, $t2 );
        if( !pParsed.IsEmpty() )
        {
            ObjPtr pNode;
            pNode.NewObj( clsid( CStDirectAddressNode ) );
            CStDirectAddressNode* pda = pNode;
            pda->m_strAddress = $t2.text;
            pda->m_eAddrType =
                CStDirectAddressNode::datRpcf;
            pda->m_pParsed = pParsed;
            pda->SetTokens( $t2, $t2 );
            $pAddr = pNode;
        }
    }}
    ;

fb_type_access
    : instance_path
//  | (instance_path '.')? ( std_fb_name | derived_fb_name )
    ;

loc_var_spec_init returns [ ObjPtr pTypeInfo ]
    : s1=simple_spec_init
    {{ $pTypeInfo = $s1.pTypeInfo; }}
    | s2=array_spec_init
    {{ $pTypeInfo = $s2.pTypeInfo; }}
    | s3=struct_spec_init
    {{ $pTypeInfo = $s3.pTypeInfo; }}
    | s4=string_spec_init
    {{ $pTypeInfo = $s4.pTypeInfo; }}
    ;

opt_constant returns [ gint32 tokid ]
    : /* empty */
    { $tokid = 0; }
    | TOK_CONSTANT
    { $tokid = stparser::TOK_CONSTANT; }
    ;

loc_partly_var returns [ ObjPtr pElemInfo ]
    // IEC spec bug: the enclosing var_decls_init_set list supplies the
    // trailing ';' via its own 'semicolons'
    : id=identifier TOK_AT pa=TOK_PART_ADDR TOK_COLON vs=var_spec
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();

        StrVecPtr pvecNames( true );
        ( *pvecNames )().push_back(
            $id.ctx->getText() );

        ObjPtr pAddrNode;
        ObjPtr pParsed =
            stc::ParsePeriAddr( pCtx, $pa );
        if( !pParsed.IsEmpty() )
        {
            pAddrNode.NewObj(
                clsid( CStDirectAddressNode ) );
            auto pda = ( CStDirectAddressNode* )pAddrNode;
            pda->m_strAddress = $pa.text;
            pda->m_eAddrType =
                CStDirectAddressNode::datPeripheral;
            pda->m_pParsed = pParsed;
            pda->m_bPartialAddr = true;
            pda->SetTokens( $pa, $pa );
        }

        CParamList oElemInfo;
        oElemInfo.Push( pvecNames );
        oElemInfo.SetIntProp(
            propStRuleId, RuleLoc_partly_var );
        oElemInfo.SetObjPtr(
            propStTypeData, $vs.pTypeInfo );
        if( !pAddrNode.IsEmpty() )
            oElemInfo.SetObjPtr(
                propStDirectAddr, pAddrNode );
        oElemInfo.SetIntPtr(
            4, ( guint32* )$id.start );
        oElemInfo.SetIntPtr(
            5, ( guint32* )$vs.stop );
        $pElemInfo = oElemInfo.GetCfg();
    }}
    ;

var_spec returns [ ObjPtr pTypeInfo ]
    : ss=simple_spec
    {{ $pTypeInfo = $ss.pTypeInfo; }}
    | as=array_spec
    {{ $pTypeInfo = $as.pTypeInfo; }}
    | sta=struct_type_access
    {{
        // a named struct type: resolve it like a
        // derived_type_access
        CParamList oParams;
        oParams.Push( $sta.ctx->getText() );
        oParams.Push(
            ( guint32 )RuleDerived_type_access );
        $pTypeInfo = oParams.GetCfg();
    }}
    | sts=string_spec
    {{ $pTypeInfo = $sts.pTypeInfo; }}
    ;

// Virtual tokens for various purposes
prog_output_access
    : tokid_dot symbolic_variable
    ;

// Array conformant declaration
array_conform_decl
    : variable_list TOK_COLON array_conformand
    ;

array_conformand
    : TOK_ARRAY TOK_LBRACKET varied_length_dim_list TOK_RBRACKET TOK_OF data_type_access
    ;

varied_length_dim_list
    : TOK_MUL ( TOK_COMMA TOK_MUL )*
    ;

// Array var declaration
array_var_decl
    : identifier_list TOK_COLON array_spec_init
    ;

// Bit string type name
bit_str_type_name
    : bool_type_name
    | multibits_type_name
    ;

// Class instance name
class_instance_name
    : instance_path (caret_list)?
    ;

// External sepc
external_spec returns [ ObjPtr pTypeInfo ]
    : ss=simple_spec
    {{ $pTypeInfo = $ss.pTypeInfo; }}
    | as=array_spec
    {{ $pTypeInfo = $as.pTypeInfo; }}
    | struct_type_access 
    {{ /*unreachable */ }}
    | fb_type_access 
    {{ /*unreachable */ }}
    | ref_type_access 
    {{ /*unreachable */ }}
    ;

// External var decls (for functions)
external_var_decls
    : TOK_VAR_EXTERNAL oc=opt_constant ed=external_decls? TOK_END_VAR
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        bool bConstant =
            ( $oc.tokid == stparser::TOK_CONSTANT );
        stc::var_decl::BuildStExternalVars(
            pCtx, $ed.pList, bConstant );
    }}
    ;

// Function access
func_name
    : std_func_name 
    | derived_func_name
    ;

std_func_name
    : ( TOK_SIN | TOK_ABS | TOK_SQRT | TOK_LN |
        TOK_EXP | TOK_LOG | TOK_SIN | TOK_COS )
    | { IsStdFuncName() }? identifier
    ;

func_access
    : ( namespace_hierarchy TOK_DOT )? func_name
    ;

// Global var decl
global_var_decl returns [ ObjPtr pDecl ]
    : gs=global_var_spec TOK_COLON gts=global_var_type_set
    {{
        CParamList oDecl;
        oDecl.Push( $gs.pNames );
        oDecl.SetObjPtr( propStTypeData, $gts.pTypeInfo );
        if( !$gs.pAddr.IsEmpty() )
            oDecl.SetObjPtr( propStDirectAddr, $gs.pAddr );
        // the source span, for diagnostics and symbol tokens
        oDecl.SetIntPtr( 4, ( guint32* )$gs.start );
        oDecl.SetIntPtr( 5, ( guint32* )$gs.stop );
        $pDecl = oDecl.GetCfg();
    }}
    ;

global_var_name
    : identifier
    ;

global_var_spec returns [ ObjPtr pNames, ObjPtr pAddr ]
    : first=global_var_name ( TOK_COMMA rest+=global_var_name )*
    {{
        StrVecPtr pvecNames( true );
        auto& vecNames = ( *pvecNames )();
        vecNames.push_back( $first.ctx->getText() );
        for( auto& elem : $rest )
            vecNames.push_back( elem->getText() );
        $pNames = pvecNames;
    }}
    | gvn=global_var_name la=locate_at
    {{
        StrVecPtr pvecNames( true );
        ( *pvecNames )().push_back( $gvn.ctx->getText() );
        $pNames = pvecNames;
        $pAddr = $la.pAddr;
    }}
    ;

// A bare type name (data type, FB, class or interface) is
// parsed by simple_spec_init/simple_type_access as a derived
// access; the symbol kind decides what it is at resolution time.
// The fb_type_access alternative is kept as a reminder of the
// spec shape, but it is shadowed by the same instance_path and
// is unreachable.
global_var_type_set returns [ ObjPtr pTypeInfo ]
    : lsi=loc_var_spec_init
    { $pTypeInfo = $lsi.pTypeInfo; }
    | fta=fb_type_access
    { /* unreachable */ }
    ;

// Config init
config_init
    : TOK_VAR_CONFIG (config_inst_init semicolons)* TOK_END_VAR
    ;

// More missing rules

// Class method/property decl list
class_method_or_property_decl_list
    : class_method_or_property_decl
    | class_method_or_property_decl_list class_method_or_property_decl
    ;

class_method_or_property_decl
    : method_decl
    | property_decl
    ;

// Method decl
method_decl returns [ ObjPtr pDecl ]
    : TOK_METHOD asp=access_spec? 
    fbm=opt_fb_modifier ovr=opt_override
    name=method_name
    dta=opt_data_type_access
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        auto& ost = pCtx->m_oSymTab;

        ObjPtr pObj;
        pObj.NewObj( clsid( CStMethodDecl ) );
        auto pmd = ( CStMethodDecl* )pObj;
        std::string strName = $name.ctx->getText();
        pmd->m_iTypeId = stparser::TOK_METHOD;
        pmd->m_iDirectType = stparser::TOK_METHOD;
        if( $fbm.ctx != nullptr )
            pmd->m_eModifier =
                ( CStFunctionBlockDecl::enumModifier )
                $fbm.iMod;
        if( $asp.ctx )
            pmd->m_eAccessType =
                ( enumVarAccessType )$asp.iAcc;

        if( !$dta.pDataInfo.IsEmpty() )
        {
            pmd->m_bReturn = true;
            ObjPtr pTypeNode;
            gint32 ret = type_decl::BuildStTypeNode(
                $dta.pDataInfo, pTypeNode, pCtx ); 
            if( SUCCEEDED( ret ) )
                pmd->m_pReturnType = pTypeNode;
            else if( ERROR( ret ) )
            {
                pCtx->LogError( $dta.start,
                    "Error: unexpected error '%s'(%d)",
                    $dta.ctx->getText(), ret );
            }
        }
        pmd->m_bOverride = $ovr.bOverride;

        RegStObj( pObj );
        auto pSym = ost.DeclareScopeOwner(
            symMethod, scopePou,
            strName, pObj );
        if( pSym.IsEmpty() )
        {
            pCtx->LogError( $name.start,
                "Error: '%s' already defined",
                strName.c_str() );
            // keep the members out of the
            // enclosing scope
            ost.PushScope( scopePou, strName );
        }
        else
        {
            pmd->m_pSymbol = pSym;
            pSym->m_hDeclNode = pmd->GetHandle();
        }
        $pDecl = pObj;
    }}
    method_var_decls*
    body=func_body
    TOK_END_METHOD
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        auto& ost = pCtx->m_oSymTab;
        auto pmd = ( CStMethodDecl* )$pDecl;
        if( pmd != nullptr )
        {
            auto pSym = pmd->m_pSymbol;
            if( pSym != nullptr )
                pSym->SetTokens( $TOK_METHOD,
                    $TOK_END_METHOD );
            pmd->m_pStmtList = $body.pStmtList;
            ost.PopScope();
        }
        // NOTE: we do not resolve symbol here till the
        // end of the declaration of method owner.
    }}
    ;

// Method decl list
method_decl_list returns [ std::vector< ObjPtr > vecMethods ]
    : d+=method_decl+
    {{
        for( auto& elem : $d )  
            $vecMethods.push_back( elem->pDecl );
    }}
    ;

// Method var decls
method_var_decls
    : io_var_decls
    | func_var_decls
    | temp_var_decls
    ;

// Global var decls
global_var_decls returns [ ObjPtr pDecls ]
    : TOK_VAR_GLOBAL intro=opt_internal rc=retain_or_constant?
      gl=global_var_decl_list? TOK_END_VAR
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        auto& ost = pCtx->m_oSymTab;

        ObjPtr pObj;
        pObj.NewObj( clsid( CStGlobalVarDeclsNode ) );
        auto pgvl = ( CStGlobalVarDeclsNode* )pObj;
        pgvl->m_pScope = ost.GetCurrentScope();
        pgvl->m_bInternal =
            ( $intro.ctx->TOK_INTERNAL() != nullptr );
        if( $rc.ctx )
        {
            pgvl->m_bConstant =
                ( $rc.tokid == stparser::TOK_CONSTANT );
            pgvl->m_bRetain =
                ( $rc.tokid == stparser::TOK_RETAIN );
        }

        if( $gl.ctx != nullptr && !$gl.pList.IsEmpty() )
        {
            // VAR_GLOBAL INTERNAL marks the block internal; a
            // plain VAR_GLOBAL keeps the public default
            enumVarAccessType iat =
                pgvl->m_bInternal ?
                vaInternal : vaPublic;
            stc::var_decl::BuildStVarDecls( pCtx,
                $gl.pList, CStVarDeclNode::vcGlobal,
                pgvl->m_bConstant, pgvl->m_bRetain,
                false, iat,
                pgvl->m_vecGlobalVars,
                ( CStAstNodeBase* )pObj );
        }

        $pDecls = pObj;
    }}
    ;

retain_or_constant returns [ gint32 tokid ]
    : TOK_RETAIN
    { $tokid = stparser::TOK_RETAIN; }
    | TOK_CONSTANT
    { $tokid = stparser::TOK_CONSTANT; }
    ;

global_var_decl_list returns [ ObjPtr pList ]
    : first=global_var_decl TOK_SEMICOLON
      ( rest+=global_var_decl TOK_SEMICOLON )*
    {{
        ObjVecPtr pvec( true );
        auto& vec = ( *pvec )();
        if( !$first.pDecl.IsEmpty() )
            vec.push_back( $first.pDecl );
        for( auto& elem : $rest )
        {
            if( elem == nullptr ||
                elem->pDecl.IsEmpty() )
                continue;
            vec.push_back( elem->pDecl );
        }
        $pList = pvec;
    }}
    ;

// In/out decls
in_out_decls
    : TOK_VAR_IN_OUT
      ( d+=in_out_var_decl TOK_SEMICOLON )*
      TOK_END_VAR
    {{
        ObjPtr pList;
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                pList, p->pElemInfo );
        }
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        stc::var_decl::BuildStVarDeclsForCurrentPou(
            pCtx, pList, CStVarDeclNode::vcInOut,
            false, false, false );
    }}
    ;

in_out_var_decl_list
    : (in_out_var_decl TOK_SEMICOLON)+
    ;

in_out_var_decl returns [ ObjPtr pElemInfo ]
    : vd=var_decl
    {{ $pElemInfo = $vd.pElemInfo; }}
    | lvd=loc_var_decl
    {{ $pElemInfo = $lvd.pElemInfo; }}
    | fb_decl_no_init
    | array_conform_decl
    ;

// Interface spec init
interface_spec_init
    : variable_list (TOK_ASSIGN interface_value)?
    ;

// Interface value
interface_value
    : symbolic_variable
    | fb_instance_name
    | class_instance_name
    | TOK_NULL
    ;

// Multibits type name
multibits_type_name
    : TOK_BYTE
    | TOK_WORD
    | TOK_DWORD
    | TOK_LWORD
    ;

// Multi-part access
multibit_part_access returns [ std::pair< int, Variant > oValPair ]
    : TOK_DOT TOK_INT
    {
        do{
            auto initValue = ParseStNumericLiteral(
                $TOK_INT.text.c_str(), TOK_INT );
            auto& pValue = initValue.second;
            if( pValue.IsEmpty() )
            {
                //TODO: emit error
                break;
            }
            $oValPair = { TOK_INT, Variant( pValue ) };

        }while( 0 );
    }
    | TOK_DOT tma=TOK_MULTPART_ACCESS
    {
        $oValPair = { TOK_MULTPART_ACCESS, Variant( $tma.text ) };
    }
    ;

// Instance specific init
config_inst_init
    : resource_name TOK_DOT prog_name TOK_DOT instance_tail
    ;

// Resource name
resource_name
    : identifier
    ;

// Program name
prog_name
    : identifier
    ;

// Instance tail
instance_tail
    : opt_fb_inst_or_class_inst instance_tail1 
    ;

// Instance tail 1
instance_tail1
    : variable_name locate_at TOK_COLON loc_var_spec_init
    | instance_tail2 TOK_ASSIGN struct_init
    ;

// Instance tail 2
instance_tail2
    : fb_instance_name TOK_COLON fb_type_access
    | class_instance_name TOK_COLON class_type_access
    ;

// FB instance name
fb_instance_name
    : instance_path (caret_list)?
    ;

// Numeric type name
numeric_type_name
    : int_type_name
    | real_type_name
    ;

// Optional by step
opt_by_step
    : /* empty */
    | TOK_BY expression
    ;

// Optional else statement
else_statement
    : TOK_ELSE stmt_list
    ;


// Optional FB instance list
opt_fb_inst_or_class_inst
    : ( fb_inst_name_or_class_inst_name TOK_DOT )*
    ;

// Optional FB modifier
opt_fb_modifier returns [ gint32 iMod ]
    : /* empty */
    | d=fb_modifier
    { $iMod = $d.iMod; }
    ;

// Optional in-out var decl list
opt_in_out_var_decl_list
    : /* empty */
    | in_out_var_decl_list
    ;

// Optional locate at
opt_locate_at
    : /* empty */
    | locate_at
    ;

// Optional method var decls
opt_method_var_decls
    : /* empty */
    | method_var_decls
    ;

// Prog var decls set list
prog_var_decls_set_list
    // SPEC extention: allowing semicolons between var
    // declaration blocks
    : ( prog_var_decls_set opt_semicolons)*
    ;

// More missing

// Optional semicolons
opt_semicolons
    : /* empty */
    | semicolons
    ;

// Optional temp var member list
opt_temp_var_member_list
    : /* empty */
    | temp_var_member_list
    ;

// Optional var decls init set
opt_var_decls_init returns [ ObjPtr pList ]
    : ( d+=var_decls_init_set semicolons )*
    {{
        for( auto& p : $d )
        {
            if( p == nullptr )
                continue;
            stc::var_decl::AppendStDecl(
                $pList, p->pElemInfo );
        }
    }}
    ;

// Param assignment
param_assign returns [ ObjPtr pItem ]
    : ( name=variable_name TOK_ASSIGN)? e=expression
    {{
        // param[ 0 ] is lhs variable name
        // param[ 1 ] is rhs expression
        // param[ 2 ] is the assignment operator.
        // it could be instance of CStExpressionNode or
        // CStSymbolicVariableRef 
        // param[ 3 ] is valid when it is an output
        // parameter, to tell if 'not' is present
        CParamList oItem;
        if( $name.ctx )
            oItem.Push( $name.ctx->getText() );
        else
            oItem.Push( "" );
        oItem.Push( $e.pExpr );
        oItem.Push( ( guint32 )
            stparser::TOK_ASSIGN );
        $pItem = oItem.GetCfg();

    }}
    | ra=ref_assign
    {{
        /* this alternative is only reachable when the
         * rhs is ref_deref
        */
        CParamList oItem( $ra.pItem );
        oItem.Push( ( guint32 )
            stparser::TOK_ASSIGN );
        oItem.SetIntProp(
            propStRuleId, RuleRef_assign );
        $pItem = $ra.pItem;
    }}
    | TOK_NOT? name=variable_name TOK_OUTPUT_ASSIGN sv=symbolic_variable
    {{
        CParamList oItem;
        oItem.Push( $name.ctx->getText() );
        oItem.Push( $sv.pExpr );
        oItem.Push( ( guint32 )
            stparser::TOK_OUTPUT_ASSIGN );
        if( $TOK_NOT )
            oItem.Push( true );
        $pItem = oItem.GetCfg();
    }}
    ;

// Param assignments
param_assign_list returns [ ObjPtr pParamList ]
    : pa=param_assign ( TOK_COMMA rest+=param_assign )*
    {
        ObjVecPtr pvecObjs( true );
        auto& vecObjs = ( *pvecObjs )();
        vecObjs.push_back( $pa.pItem );
        for( auto& elem : $rest )
            vecObjs.push_back( elem->pItem );
    }
    ;

// Prog access decl
prog_access_decl
    : identifier TOK_COLON symbolic_variable multibit_part_access? TOK_COLON
    data_type_access access_direction?
    ;

// Prog access decls
prog_access_decls
    : TOK_VAR_ACCESS (prog_access_decl semicolons)* TOK_END_VAR
    ;

// Prog decl
prog_decl
    : TOK_PROGRAM opt_internal prog_type_name prog_var_decls_set_list fb_body TOK_END_PROGRAM
    ;

prog_type_name
    : identifier
    | keywords
    ;

// Prog var decls set
prog_var_decls_set
    : fb_io_var_decls
    | func_var_decls
    | global_var_decls
    | temp_var_decls
    | other_var_decls
    | prog_access_decls
    ;


property_name:
    identifier
    ;

// Property decl
property_decl returns [ ObjPtr pDecl ]
    : sg=setter_or_getter asp=access_spec?
    fbm=opt_fb_modifier ovr=opt_override
    name=property_name TOK_COLON dta=data_type_access
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        auto& ost = pCtx->m_oSymTab;

        ObjPtr pObj;
        pObj.NewObj( clsid( CStPropertyDecl ) );
        auto ppd = ( CStPropertyDecl* )pObj;
        std::string strName = $name.ctx->getText();
        ppd->m_iTypeId = $sg.start->getType();
        ppd->m_iDirectType = ppd->m_iTypeId;

        if( $fbm.ctx != nullptr )
            ppd->m_eModifier =
                ( CStFunctionBlockDecl::enumModifier )
                $fbm.iMod;
        if( $asp.ctx )
            ppd->m_eAccessType =
                ( enumVarAccessType )$asp.iAcc;

        RegStObj( pObj );
        if( !$dta.pDataInfo.IsEmpty() )
        {
            if( ppd->m_iTypeId == TOK_PROPERTY_GET )
                ppd->m_bReturn = true;
            gint32 ret = 0;
            ObjPtr pTypeNode;
            ret = type_decl::BuildStTypeNode(
                $dta.pDataInfo, pTypeNode, pCtx ); 
            if( SUCCEEDED( ret ) )
                ppd->m_pReturnType = pTypeNode;
            else if( ERROR( ret ) )
            {
                pCtx->LogError( $dta.start,
                    "Error: unexpected error '%s'(%d)",
                    $dta.ctx->getText(), ret );
            }
        }
        else
        {
            pCtx->LogError( $dta.start,
                "Error: property '%s' missing type",
                $dta.ctx->getText() );
        }
        ppd->m_bOverride = $ovr.bOverride;
        auto pScope = ost.GetCurrentScope();
        SymVector vecOut;
        ost.LookupAllLocal( strName, vecOut );
        bool bDup = false;
        for( auto& elem : vecOut )
        {
            if( elem->m_eKind != symProperty )
                continue;
            if( elem->m_hDeclNode == INVALID_HANDLE )
                continue;
            CStPropertyDecl* ppd1 =
                GetStObj( elem->m_hDeclNode );
            if( !ppd1 )
                continue;
            if( ppd1->m_iTypeId == ppd->m_iTypeId ||
                ppd1->m_pPeer != nullptr )
            {
                pCtx->LogError( $name.start,
                    "Error: '%s' already defined",
                    strName.c_str() );
                // keep the members out of the
                // enclosing scope
                ost.PushScope( scopePou, strName );
                bDup = true;
                break;
            }
            ppd->m_pPeer = ppd1;
            ppd1->m_pPeer = ppd;
            break;
        }
        if( !bDup )
        {
            auto pSym = ost.DeclareScopeOwner(
                symProperty, scopePou,
                strName, pObj );
            if( unlikely( pSym.IsEmpty() ) )
            {
                pCtx->LogError( $name.start,
                    "Error: invalid identifier '%s' ",
                    strName.c_str() );
                // keep the members out of the
                // enclosing scope
                ost.PushScope( scopePou, strName );
            }
            else
            {
                ppd->m_pSymbol = pSym;
                pSym->m_hDeclNode = ppd->GetHandle();
            }
        }
        $pDecl = pObj;
    }}
    property_var_decl* 
    body=func_body
    TOK_END_PROPERTY
    {{
        auto pParser =
            static_cast< CStParser* >( this );
        auto pCtx = pParser->GetParseContext();
        auto& ost = pCtx->m_oSymTab;
        auto ppd = ( CStPropertyDecl* )$pDecl;
        if( ppd != nullptr )
        {
            auto pSym = ppd->m_pSymbol;
            if( pSym != nullptr )
                pSym->SetTokens( $sg.start,
                    $TOK_END_PROPERTY );
            ppd->m_pStmtList = $body.pStmtList;
            ost.PopScope();
        }
        // NOTE: we do not resolve symbol here till the
        // end of the declaration of method owner.
    }}
    ;

// Real type name
real_type_name
    : TOK_REAL_TYPE
    | TOK_LREAL_TYPE
    ;

// Final batch of missing rules

// Semicolons
semicolons
    : TOK_SEMICOLON
    | semicolons TOK_SEMICOLON
    ;

// Signed int name
signed_int_name
    : TOK_INT_TYPE | TOK_DINT | TOK_LINT | TOK_SINT
    ;

// String list
string_list
    : string_literal
    | string_literal TOK_COMMA string_list
    ;

// String spec
string_spec returns [ ObjPtr pTypeInfo ]
    : ( t1=TOK_STRING_TYPE | t2=TOK_WSTRING_TYPE | t3=TOK_USTRING_TYPE )
        ( TOK_LBRACKET const_expr TOK_RBRACKET )?
    {
        // IEC extension: replaced unsigned_int to const_expr
        CParamList oParams;
        if( $t1 )
        {
            oParams.Push( $t1.text );
            oParams.Push( TOK_STRING_TYPE );
        }
        else if( $t2 )
        {
            oParams.Push( $t2.text );
            oParams.Push( TOK_WSTRING_TYPE );
        }
        else if( $t3 )
        {
            oParams.Push( $t3.text );
            oParams.Push( TOK_USTRING_TYPE );
        }
        
        if( $const_expr.ctx != nullptr )
        {
            oParams.SetObjPtr( propStTypeData,
                $const_expr.pExpr );
        }
        $pTypeInfo = oParams.GetCfg();
    }
    | t4=TOK_CHAR_TYPE
    {
        CParamList oParams;
        oParams.Push( $t4.text );
        oParams.Push( TOK_CHAR_TYPE );
        $pTypeInfo = oParams.GetCfg();
    }
    | t5=TOK_WCHAR_TYPE
    {
        CParamList oParams;
        oParams.Push( $t5.text );
        oParams.Push( TOK_WCHAR_TYPE );
        $pTypeInfo = oParams.GetCfg();
    }
    | t6=TOK_UCHAR_TYPE
    {
        CParamList oParams;
        oParams.Push( $t6.text );
        oParams.Push( TOK_UCHAR_TYPE );
        $pTypeInfo = oParams.GetCfg();
    }
    ;

// Struct decl
struct_decl returns [ ObjPtr pTypeInfo ]
    : TOK_STRUCT TOK_OVERLAP? sed = struct_elem_decls TOK_END_STRUCT
    {
        CParamList oParams;
        oParams.Push( "STRUCT" );
        oParams.Push( stparser::TOK_STRUCT );
        if( $TOK_OVERLAP )
        {
            oParams.SetBoolProp(
                propStOverlap, true );
        }
        oParams.SetObjPtr(
            propStTypeData, $sed.pElemList );
        $pTypeInfo = oParams.GetCfg();
    }
    ;

// Struct elem decl
struct_elem_decls returns [ ObjPtr pElemList ]
    : first=struct_elem_decl
      ( semicolons rest+=struct_elem_decl )*
      opt_semicolons
    {
        ObjVecPtr pvec( true );
        auto& vec = ( *pvec )();
        if( !$first.pElemInfo.IsEmpty() )
            vec.push_back( $first.pElemInfo );
        for( auto& elem : $rest )
        {
            if( elem == nullptr ||
                elem->pElemInfo.IsEmpty() )
                continue;
            vec.push_back( elem->pElemInfo );
        }
        if( vec.empty() )
            $pElemList.Clear();
        else
            $pElemList = pvec;
    }
    ;

struct_elem_decl returns [ ObjPtr pElemInfo ]
    : sen=struct_elem_name ( la=locate_at mpa=multibit_part_access? )? TOK_COLON seis=struct_elem_init_set
    {
        CParamList oElemInfo;
        oElemInfo.Push( $sen.ctx->getText() );
        oElemInfo.SetObjPtr(
            propStTypeData, $seis.pTypeInfo );
        if( $la.ctx )
            oElemInfo.SetObjPtr(
                propStDirectAddr, $la.pAddr );
        if( $mpa.ctx )
        {
            CParamList oMba;
            oMba.SetIntProp( 0,
                ( guint32 )$mpa.oValPair.first );
            if( $mpa.oValPair.second.m_iType != typeNone )
                oMba.SetProperty(
                    1, $mpa.oValPair.second );
            oElemInfo.SetObjPtr(
                propStMbaValue, oMba.GetCfg() );
        }
        $pElemInfo = oElemInfo.GetCfg();
    }
    | vdi=var_decl_init
    {
        $pElemInfo = $vdi.pElemInfo;
    }
    ;

struct_elem_name
    : identifier
    ;

struct_elem_init_set returns [ ObjPtr pTypeInfo ]
    : s1=simple_spec_init
    {{ $pTypeInfo = $s1.pTypeInfo; }}
    | s2=subrange_spec_init
    {{ $pTypeInfo = $s2.pTypeInfo; }}
    | s3=ref_spec_init
    {{ $pTypeInfo = $s3.pTypeInfo; }}
    | s4=string_spec_init
    {{ $pTypeInfo = $s4.pTypeInfo; }}
    | s5=array_spec_init
    {{ $pTypeInfo = $s5.pTypeInfo; }}
    | s6=struct_spec_init
    {{ $pTypeInfo = $s6.pTypeInfo; }}
    ;

// Struct spec
struct_spec returns [ ObjPtr pTypeInfo ]
    : sd=struct_decl
    { $pTypeInfo = $sd.pTypeInfo; }
    | ssi=struct_spec_init
    { $pTypeInfo = $ssi.pTypeInfo; }
    ;

// Struct var decl
struct_var_decl
    : variable_list TOK_COLON struct_type_access
    ;

// Struct var decl init
struct_var_decl_init returns [ ObjPtr pVarInfo ]
    : vl=variable_list TOK_COLON asi=struct_spec_init
    {{
         CParamList oElemInfo;
         oElemInfo.Push( $vl.pvecNames );
         oElemInfo.SetIntProp(
            propStRuleId, RuleStruct_var_decl_init );
         oElemInfo.SetObjPtr(
            propStTypeData, $asi.pTypeInfo );
         oElemInfo.SetIntPtr(
            4, ( guint32* )$vl.start );
         oElemInfo.SetIntPtr(
            5, ( guint32* )$asi.stop );
        $pVarInfo = oElemInfo.GetCfg();
    }}
    ;

// Task config list
task_config_list
    : task_config+
    ;

// Temp var member
temp_var_member
    : var_decl
    | ref_var_decl
    | interface_var_decl
    ;

// Temp var member list
temp_var_member_list
    : temp_var_member semicolons
    | temp_var_member_list temp_var_member semicolons
    ;

// Unsigned int name
unsigned_int_name
    : TOK_UINT | TOK_UDINT | TOK_ULINT | TOK_USINT
    ;

// Var decl init set
// Uses semantic predicates to disambiguate based on symbol table lookup
var_decl_init_set
    : var_decl_init_simple_set
    ;

// Ambiguous type reference - unresolved until symbol table is complete
ambiguous_type_ref
    : variable_list TOK_COLON instance_path
    ;

// Var decl init simple set
// Uses semantic predicates to further disambiguate simple type declarations
var_decl_init_simple_set returns [ ObjPtr pTypeInfo ]
    : s1=simple_spec_init
    {{ $pTypeInfo = $s1.pTypeInfo; }}
    | s2=subrange_spec_init
    {{ $pTypeInfo = $s2.pTypeInfo; }}
    | s3=ref_spec_init
    {{ $pTypeInfo = $s3.pTypeInfo; }}
    | s4=string_spec_init
    {{ $pTypeInfo = $s4.pTypeInfo; }}
    ;

ambiguous_spec_decl
    : simple_type_access ( TOK_ASSIGN expression )?
    | subrange_type_access ( TOK_ASSIGN int_type_name )?
    ;

// Var decls init set
var_decls_init_set returns [ ObjPtr pElemInfo ]
    : vdi=var_decl_init
    {{ $pElemInfo = $vdi.pElemInfo; }}
    | lvd=loc_var_decl
    {{ $pElemInfo = $lvd.pElemInfo; }}
    | lpv=loc_partly_var
    {{ $pElemInfo = $lpv.pElemInfo; }}
    ;

// Var member init
var_type returns [ ObjPtr pTypeInfo ]
    : s1=simple_spec_init
    {{ $pTypeInfo = $s1.pTypeInfo; }}
    | s2=string_spec
    {{ $pTypeInfo = $s2.pTypeInfo; }}
    // BUGBUG: IEC spec declared variable_list
    // twice with array_var_decl
    // | avd=array_var_decl
    | avd=array_spec
    {{
        $pTypeInfo = $avd.pTypeInfo;
    }}
    // BUGBUG: IEC spec declared variable_list
    // twice with struct_var_decl
    //| svd=struct_var_decl
    | svd=struct_type_access
    {{
        /* unreachable alternative */
        DebugPrint( $svd.start->getLine(),
            "We should not be here "
            "'var_type:struct_type_access'" );
    }}
    | sd=struct_decl
    {{ 
        $pTypeInfo = $sd.pTypeInfo;
    }}
    ;

keywords
    : TOK_SINGLE | TOK_INTERVAL | TOK_PRIORITY 
    | TOK_EXTERNAL
    ;

keywords1
    : TOK_VAR | TOK_END_VAR | TOK_END_PROGRAM
    | TOK_VAR_GLOBAL | TOK_VAR_INPUT | TOK_VAR_OUTPUT | TOK_VAR_IN_OUT
    | TOK_VAR_TEMP | TOK_VAR_EXTERNAL | TOK_VAR_CONFIG | TOK_VAR_ACCESS
    | TOK_VAR_STAT | TOK_CONSTANT 
    | TOK_INT_TYPE | TOK_DINT | TOK_UDINT | TOK_LINT | TOK_ULINT | TOK_SINT | TOK_USINT
    | TOK_FUNCTION | TOK_END_FUNCTION | TOK_FUNCTION_BLOCK | TOK_END_FUNCTION_BLOCK 
    | TOK_STRUCT | TOK_END_STRUCT | TOK_PROPERTY | TOK_END_PROPERTY
    | TOK_METHOD | TOK_END_METHOD | TOK_TYPE | TOK_END_TYPE
    | TOK_BOOL | TOK_BYTE | TOK_WORD | TOK_DWORD | TOK_LDWORD | TOK_REAL_TYPE | TOK_LREAL_TYPE
    | TOK_STRING_TYPE | TOK_WSTRING_TYPE | TOK_USTRING_TYPE
    | TOK_CHAR_TYPE | TOK_WCHAR_TYPE | TOK_UCHAR_TYPE
    | TOK_END_INTERFACE | TOK_END_CLASS
    | TOK_IF | TOK_THEN | TOK_ELSE | TOK_ELSIF | TOK_END_IF
    | TOK_CASE | TOK_OF | TOK_END_CASE | TOK_FOR | TOK_TO | TOK_BY | TOK_DO
    | TOK_END_FOR | TOK_WHILE | TOK_END_WHILE | TOK_REPEAT | TOK_UNTIL | TOK_END_REPEAT
    | TOK_ARRAY | TOK_TIME_TYPE | TOK_LTIME_TYPE | TOK_DATE_TYPE | TOK_LDATE_TYPE
    | TOK_EXTENDS | TOK_IMPLEMENTS | TOK_ABSTRACT | TOK_FINAL | TOK_OVERRIDE
    | TOK_SUPER | TOK_THIS | TOK_PROPERTY_GET | TOK_PROPERTY_SET
    | TOK_PRIVATE | TOK_PUBLIC | TOK_PROTECTED | TOK_INTERNAL
    | TOK_REFERENCE | TOK_REF_TO | TOK_REF | TOK_NULL
    | TOK_END_RESOURCE | TOK_ON | TOK_END_CONFIGURATION 
    | TOK_WITH | TOK_RETAIN | TOK_NON_RETAIN | TOK_PERSISTENT
    | TOK_MOD | TOK_AND | TOK_OR | TOK_XOR | TOK_NOT
    | TOK_READ_ONLY | TOK_READ_WRITE | TOK_ATTRIBUTE | TOK_INFO
    | TOK_END_REGION | TOK_END_NAMESPACE
    | TOK_TRUE | TOK_FALSE | TOK_RETURN | TOK_CONTINUE | TOK_EXIT
    | TOK_LWORD
    | TOK_USING | TOK_NAMESPACE 
    | TOK_REGION | TOK_INCLUDE | TOK_OVERLAP
    | TOK_CONFIGURATION | TOK_TASK | TOK_RESOURCE
    | TOK_INTERFACE | TOK_CLASS | TOK_PROGRAM | TOK_AT 
    ;
    
